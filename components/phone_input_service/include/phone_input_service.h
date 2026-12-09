#ifndef PHONE_INPUT_SERVICE_H_
#define PHONE_INPUT_SERVICE_H_

#include <cstdint>
#include <string>

#include "esp_err.h"

// "Type on phone" (Fenlog design C20): there is no on-screen keyboard. While a text field is
// open, a small web page on the device takes the text from a phone on the same network. The page
// only accepts input while a session is open and the 4-digit code shown on the screen matches.
namespace phone_input_service {

struct Session {
    std::string url;      // "http://fenlog.local" (or with ":port")
    std::string ip_text;  // "http://192.168.1.23" -- fallback when mDNS does not resolve
    std::string code;     // 4 digits
};

// Runs on the esp_timer task (never on the HTTP server task), once per accepted text.
using TextHandler = void (*)(const std::string& text, void* context);

// Starts the web page on `port` (80 normally; another port while the setup portal owns 80).
// Fails with ESP_ERR_INVALID_STATE when the device has no IP address.
esp_err_t Begin(const std::string& field_name, uint16_t port, TextHandler handler, void* context,
                Session* session);
// Stops the web page. Safe to call when no session is open.
void End();
bool IsActive();

}  // namespace phone_input_service

#endif  // PHONE_INPUT_SERVICE_H_
