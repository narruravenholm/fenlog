#include "phone_input_service.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"

#if __has_include("mdns.h")
#include "mdns.h"
#define PHONE_INPUT_HAS_MDNS 1
#else
#define PHONE_INPUT_HAS_MDNS 0
#endif

namespace phone_input_service {
namespace {

constexpr const char* kTag = "PhoneInput";
constexpr const char* kHostname = "fenlog";
constexpr size_t kMaxBodyBytes = 2048;

std::mutex s_mutex;
httpd_handle_t s_server = nullptr;
bool s_active = false;
std::string s_field_name;
std::string s_code;
TextHandler s_handler = nullptr;
void* s_context = nullptr;
std::string s_pending_text;
esp_timer_handle_t s_deliver_timer = nullptr;
bool s_mdns_started = false;

std::string HtmlEscape(const std::string& in)
{
    std::string out;
    for (char c : in) {
        switch (c) {
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            default: out += c; break;
        }
    }
    return out;
}

int HexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string UrlDecode(const std::string& in)
{
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out += ' ';
        } else if (in[i] == '%' && i + 2 < in.size() && HexValue(in[i + 1]) >= 0 &&
                   HexValue(in[i + 2]) >= 0) {
            out += static_cast<char>(HexValue(in[i + 1]) * 16 + HexValue(in[i + 2]));
            i += 2;
        } else {
            out += in[i];
        }
    }
    return out;
}

std::string FormValue(const std::string& body, const char* key)
{
    const std::string needle = std::string(key) + "=";
    size_t pos = 0;
    while (pos < body.size()) {
        const size_t end = body.find('&', pos);
        const std::string pair = body.substr(pos, end == std::string::npos ? std::string::npos
                                                                            : end - pos);
        if (pair.compare(0, needle.size(), needle) == 0) {
            return UrlDecode(pair.substr(needle.size()));
        }
        if (end == std::string::npos) {
            break;
        }
        pos = end + 1;
    }
    return {};
}

esp_err_t SendPage(httpd_req_t* request, const std::string& message)
{
    std::string field;
    bool active = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        field = s_field_name;
        active = s_active;
    }
    // Fenlog design S62 (phone side): black on white, bold, 2 px bordered fields, black button.
    std::string html =
        "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport "
        "content='width=device-width,initial-scale=1'><title>Fenlog</title><style>"
        "*{box-sizing:border-box}body{font-family:Inter,-apple-system,Segoe UI,Roboto,sans-serif;"
        "color:#000;background:#fff;max-width:26em;margin:0 auto;padding:28px 18px}"
        "h1{font-size:30px;font-weight:900;margin:0}"
        ".sub{font-size:16px;font-weight:600;color:#666;margin:6px 0 30px}"
        "label{display:block;font-size:16px;font-weight:900;margin:0 0 20px}"
        "input,textarea{display:block;width:100%;margin-top:8px;padding:12px 14px;font:inherit;"
        "font-size:20px;font-weight:700;border:2px solid #000;border-radius:8px;outline:0}"
        "textarea{height:6.5em;resize:vertical}input:focus,textarea:focus{border-width:3px}"
        "button{width:100%;height:56px;margin-top:6px;border:0;border-radius:10px;background:#000;"
        "color:#fff;font:inherit;font-size:20px;font-weight:900}"
        ".hint{font-size:14px;font-weight:600;color:#666;margin-top:20px;line-height:1.4}"
        ".msg{border:2px solid #000;border-radius:8px;padding:12px 14px;font-size:16px;"
        "font-weight:800;margin:0 0 24px}"
        "</style></head><body><h1>Fenlog</h1><p class=sub>Type for your device</p>";
    if (!message.empty()) {
        html += "<p class=msg>" + HtmlEscape(message) + "</p>";
    }
    if (active) {
        std::string lower = field;
        for (char& c : lower) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        const bool secret = lower.find("password") != std::string::npos ||
                            lower.find("key") != std::string::npos;
        html += "<form method=post action=/type><label>" + HtmlEscape(field);
        html += secret ? "<input type=password name=text autocomplete=off required autofocus>"
                       : "<textarea name=text required autofocus></textarea>";
        html += "</label><label>Code from the screen<input name=code inputmode=numeric "
                "pattern='[0-9]*' maxlength=4 autocomplete=off required></label>"
                "<button>Send to device</button></form>"
                "<p class=hint>Text appears on the e-paper screen right away. The page closes "
                "itself when done.</p>";
    } else if (message.empty()) {
        html += "<p class=msg>Nothing to type right now. Open a text field on the device "
                "first.</p>";
    }
    html += "</body></html>";
    httpd_resp_set_type(request, "text/html");
    return httpd_resp_send(request, html.c_str(), static_cast<ssize_t>(html.size()));
}

esp_err_t HandleGet(httpd_req_t* request)
{
    return SendPage(request, {});
}

esp_err_t HandlePost(httpd_req_t* request)
{
    if (request->content_len > kMaxBodyBytes) {
        return SendPage(request, "Text is too long.");
    }
    std::string body(request->content_len, '\0');
    size_t received = 0;
    while (received < body.size()) {
        const int got = httpd_req_recv(request, body.data() + received, body.size() - received);
        if (got <= 0) {
            if (got == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            return ESP_FAIL;
        }
        received += static_cast<size_t>(got);
    }
    const std::string code = FormValue(body, "code");
    const std::string text = FormValue(body, "text");
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_active) {
            return SendPage(request, "The field on the device is closed.");
        }
        if (code != s_code) {
            return SendPage(request, "Wrong code. Check the code on the device.");
        }
        s_pending_text = text;
        // One text per session: the device closes the field when it arrives.
        s_active = false;
    }
    // Deliver off the HTTP task: the handler closes the field, which stops this server.
    if (s_deliver_timer != nullptr) {
        (void)esp_timer_start_once(s_deliver_timer, 20 * 1000);
    }
    return SendPage(request, "Sent. You can close this page.");
}

void DeliverTimerCallback(void*)
{
    TextHandler handler = nullptr;
    void* context = nullptr;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        handler = s_handler;
        context = s_context;
        text.swap(s_pending_text);
    }
    if (handler != nullptr) {
        handler(text, context);
    }
}

void StartMdnsOnce()
{
#if PHONE_INPUT_HAS_MDNS
    if (s_mdns_started) {
        return;
    }
    if (mdns_init() == ESP_OK) {
        (void)mdns_hostname_set(kHostname);
        (void)mdns_instance_name_set("Fenlog");
        (void)mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);
        s_mdns_started = true;
    } else {
        ESP_LOGW(kTag, "mDNS init failed; the page is reachable by IP only");
    }
#endif
}

bool CurrentIp(std::string* ip)
{
    for (const char* key : {"WIFI_STA_DEF", "WIFI_AP_DEF"}) {
        esp_netif_t* netif = esp_netif_get_handle_from_ifkey(key);
        esp_netif_ip_info_t info = {};
        if (netif != nullptr && esp_netif_get_ip_info(netif, &info) == ESP_OK &&
            info.ip.addr != 0) {
            char buf[20];
            std::snprintf(buf, sizeof(buf), IPSTR, IP2STR(&info.ip));
            *ip = buf;
            return true;
        }
    }
    return false;
}

}  // namespace

esp_err_t Begin(const std::string& field_name, uint16_t port, TextHandler handler, void* context,
                Session* session)
{
    std::string ip;
    if (!CurrentIp(&ip)) {
        return ESP_ERR_INVALID_STATE;
    }
    End();

    if (s_deliver_timer == nullptr) {
        const esp_timer_create_args_t args = {
            .callback = &DeliverTimerCallback,
            .arg = nullptr,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "phone_input",
            .skip_unhandled_events = false,
        };
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_create(&args, &s_deliver_timer));
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = port;
    config.ctrl_port = static_cast<uint16_t>(port + 32700);
    config.max_uri_handlers = 4;
    config.lru_purge_enable = true;
    httpd_handle_t server = nullptr;
    const esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "Starting the text page failed: %s", esp_err_to_name(err));
        return err;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = HandleGet, .user_ctx = nullptr},
        {.uri = "/type", .method = HTTP_GET, .handler = HandleGet, .user_ctx = nullptr},
        {.uri = "/type", .method = HTTP_POST, .handler = HandlePost, .user_ctx = nullptr},
    };
    for (const httpd_uri_t& route : routes) {
        (void)httpd_register_uri_handler(server, &route);
    }
    StartMdnsOnce();

    char code[8];
    std::snprintf(code, sizeof(code), "%04u", static_cast<unsigned>(esp_random() % 10000));
    const std::string port_suffix = port == 80 ? "" : ":" + std::to_string(port);
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_server = server;
        s_active = true;
        s_field_name = field_name;
        s_code = code;
        s_handler = handler;
        s_context = context;
        s_pending_text.clear();
    }
    if (session != nullptr) {
        session->url = std::string("http://") + kHostname + ".local" + port_suffix;
        session->ip_text = "http://" + ip + port_suffix;
        session->code = code;
    }
    ESP_LOGI(kTag, "Type-on-phone page open on %s%s", ip.c_str(), port_suffix.c_str());
    return ESP_OK;
}

void End()
{
    httpd_handle_t server = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        server = s_server;
        s_server = nullptr;
        s_active = false;
        s_handler = nullptr;
        s_context = nullptr;
        s_code.clear();
    }
    if (server != nullptr) {
        (void)httpd_stop(server);
    }
}

bool IsActive()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_active;
}

}  // namespace phone_input_service
