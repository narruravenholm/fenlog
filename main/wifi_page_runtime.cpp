#include "wifi_page_runtime.h"

#include <algorithm>
#include <climits>
#include <mutex>
#include <vector>

#include "epaper_ui/keyboard_controller.h"
#include "esp_log.h"
#include "feature_flags.h"
#include "gemini_service.h"
#include "overlay_runtime.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/page_focus_projection.h"
#include "ui_refresh_runtime.h"
#include "wifi_page_coordinator.h"
#include "wifi_page_interactions.h"
#include "wifi_service.h"

namespace wifi_page_runtime {
namespace {

constexpr const char* kTag = "WifiPageRuntime";
constexpr size_t kMaxScanChoices = 8;

enum class KeyboardMode : uint8_t { kNone = 0, kPassword, kGeminiKey };

std::mutex s_mutex;
WifiPageCoordinator s_coordinator = {};
int32_t s_interaction_generation = 1;
// Last state handed to the display, so an event that changes nothing renders nothing.
epaper_ui::WifiPageState s_last_rendered_state = {};
// "+ Add network": a scan was started for the picker; the picker opens when it completes.
bool s_add_scan_pending = false;
bool s_network_modal_active = false;
std::vector<wifi_service::ScannedNetwork> s_network_choices = {};
std::string s_pending_ssid = {};
KeyboardMode s_keyboard_mode = KeyboardMode::kNone;
// Settings > Sync shows this page's Sync view; set before the screen change.
bool s_open_sync_on_show = false;
void AdvanceInteractionGenerationLocked()
{
    if (s_interaction_generation == INT32_MAX) {
        s_interaction_generation = 1;
    } else {
        ++s_interaction_generation;
    }
}

footer_runtime::FooterFocusItem FooterItemForSelectedIndex(int selected_index)
{
    switch (selected_index) {
        case 1:
            return footer_runtime::FooterFocusItem::kSettings;
        case 2:
            return footer_runtime::FooterFocusItem::kWifi;
        case 3:
            return footer_runtime::FooterFocusItem::kTime;
        case 0:
            return footer_runtime::FooterFocusItem::kHome;
        case 4:
            return footer_runtime::FooterFocusItem::kSticky;
        default:
            return footer_runtime::FooterFocusItem::kNone;
    }
}

page_navigation::NavigationItemRole FooterRoleForFooterItem(footer_runtime::FooterFocusItem item)
{
    switch (item) {
        case footer_runtime::FooterFocusItem::kSettings:
            return page_navigation::NavigationItemRole::kFooterSettings;
        case footer_runtime::FooterFocusItem::kWifi:
            return page_navigation::NavigationItemRole::kFooterWifi;
        case footer_runtime::FooterFocusItem::kHome:
            return page_navigation::NavigationItemRole::kFooterHome;
        case footer_runtime::FooterFocusItem::kTime:
            return page_navigation::NavigationItemRole::kFooterTime;
        case footer_runtime::FooterFocusItem::kSticky:
            return page_navigation::NavigationItemRole::kFooterSticky;
        case footer_runtime::FooterFocusItem::kNone:
        case footer_runtime::FooterFocusItem::kFolder:
        case footer_runtime::FooterFocusItem::kMic:
        default:
            return page_navigation::NavigationItemRole::kUnknown;
    }
}

footer_runtime::ProjectionState BuildFooterProjectionStateLocked()
{
    const page_navigation::PageFocusProjection projection =
        page_navigation::ProjectPageFocus(s_coordinator.navigation_model(),
                                          page_navigation::NavigationItemSection::kWifiPageControls,
                                          s_coordinator.focus().index(),
                                          -1,
                                          -1);
    footer_runtime::ProjectionState state = {};
    state.focused_item = FooterItemForSelectedIndex(projection.footer_selected_index);
    return state;
}

bool FooterProjectionChangedForFocusIndexes(int old_focus_index, int new_focus_index)
{
    const page_navigation::PageFocusProjection old_projection =
        page_navigation::ProjectPageFocus(s_coordinator.navigation_model(),
                                          page_navigation::NavigationItemSection::kWifiPageControls,
                                          old_focus_index,
                                          -1,
                                          -1);
    const page_navigation::PageFocusProjection new_projection =
        page_navigation::ProjectPageFocus(s_coordinator.navigation_model(),
                                          page_navigation::NavigationItemSection::kWifiPageControls,
                                          new_focus_index,
                                          -1,
                                          -1);
    return FooterItemForSelectedIndex(old_projection.footer_selected_index) !=
           FooterItemForSelectedIndex(new_projection.footer_selected_index);
}

epaper_ui::WifiPageState BuildStateLocked()
{
    return s_coordinator.BuildState();
}

NetworkValues ReadValues()
{
    NetworkValues values = {};
    values.wifi = wifi_service::GetUiState();
    values.auto_switch = feature_flags::Get().wifi_auto_switch;
    const gemini_service::Snapshot gemini = gemini_service::GetSnapshot();
    values.gemini_key_set = gemini_service::HasApiKey();
    values.gemini_key_last4 = gemini.settings.api_key_last4;
    return values;
}

void Toast(const char* text)
{
    epaper_ui::ToastState toast = {};
    toast.visible = true;
    toast.body_text = text;
    (void)overlay_runtime::ShowToastForDuration(toast, 3000);
}

void KeyboardStateChanged(const epaper_ui::KeyboardState& keyboard_state,
                          epaper_ui::KeyboardIntent intent,
                          void*)
{
    if (intent != epaper_ui::KeyboardIntent::kSubmit &&
        intent != epaper_ui::KeyboardIntent::kDismiss) {
        return;
    }
    KeyboardMode mode = KeyboardMode::kNone;
    std::string ssid;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        mode = s_keyboard_mode;
        s_keyboard_mode = KeyboardMode::kNone;
        ssid = s_pending_ssid;
        s_pending_ssid.clear();
    }
    (void)overlay_runtime::DismissKeyboard();
    if (intent != epaper_ui::KeyboardIntent::kSubmit) {
        return;
    }
    const std::string& text = keyboard_state.input.value_text;
    if (mode == KeyboardMode::kPassword && !ssid.empty()) {
        if (wifi_service::ConnectToNetwork(ssid, text, true)) {
            Toast("Connecting...");
        }
    } else if (mode == KeyboardMode::kGeminiKey && !text.empty()) {
        gemini_service::SettingsPatch patch = {};
        patch.has_api_key = true;
        patch.api_key = text;
        const gemini_service::Result result = gemini_service::ApplySettingsPatch(patch);
        Toast(result.success ? "Gemini key saved" : "Key not saved");
        (void)SyncFromService(true);
    }
}

esp_err_t ShowTextKeyboard(KeyboardMode mode, const std::string& label, bool password)
{
    epaper_ui::KeyboardState keyboard_state = {};
    keyboard_state.visible = true;
    keyboard_state.input.label_text = label;
    keyboard_state.input.focused = true;
    keyboard_state.input.active = true;
    keyboard_state.input.password_mode = password;
    keyboard_state.input.max_length = mode == KeyboardMode::kGeminiKey ? 128 : 64;
    keyboard_state.layout = epaper_ui::KeyboardLayoutKind::kLettersLower;
    keyboard_state.selected_key_index = 0;
    keyboard_state.shift_locked = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_keyboard_mode = mode;
    }
    return overlay_runtime::ShowKeyboard(keyboard_state, &KeyboardStateChanged, nullptr);
}

// Opens the "Add network" picker from the finished scan (strongest first, saved one left out).
void ShowNetworkPicker(const wifi_service::ScanSnapshot& scan)
{
    std::vector<wifi_service::ScannedNetwork> networks = scan.networks;
    std::sort(networks.begin(), networks.end(),
              [](const auto& a, const auto& b) { return a.rssi > b.rssi; });
    const std::string saved = wifi_service::GetUiState().ssid;
    std::vector<wifi_service::ScannedNetwork> choices;
    for (const wifi_service::ScannedNetwork& network : networks) {
        if (network.ssid.empty() || network.ssid == saved) {
            continue;
        }
        if (std::any_of(choices.begin(), choices.end(),
                        [&](const auto& c) { return c.ssid == network.ssid; })) {
            continue;
        }
        choices.push_back(network);
        if (choices.size() >= kMaxScanChoices) {
            break;
        }
    }
    if (choices.empty()) {
        Toast("No networks found");
        return;
    }
    epaper_ui::SelectModalState state = {};
    state.visible = true;
    state.title_text = "Add network";
    for (const wifi_service::ScannedNetwork& network : choices) {
        state.items.push_back({.label_text = network.ssid});
    }
    state.selected_index = 0;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_network_choices = choices;
        s_network_modal_active = true;
    }
    (void)overlay_runtime::ShowSelectModal(state);
}

}  // namespace

esp_err_t UpdateDisplayState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return display_service::SetWifiPageState(BuildStateLocked());
}

esp_err_t UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode refresh_mode)
{
    return UpdateDisplayStateAndRequestRefresh(display_service::RefreshRequest{
        .refresh_mode = refresh_mode,
    });
}

esp_err_t UpdateDisplayStateAndRequestRefresh(
    const display_service::RefreshRequest& refresh_request)
{
    return ui_refresh_runtime::Schedule(
        ui_refresh_runtime::SurfaceKey::kWifiPage, &UpdateDisplayState, refresh_request);
}

page_actions::FocusMoveOutcome MoveFocus(int delta)
{
    page_actions::FocusMoveOutcome result = {};
    int old_focus_index = -1;
    int new_focus_index = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        old_focus_index = s_coordinator.focus().index();
        result = wifi_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

wifi_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return wifi_page_interactions::HandlePrimaryActivate(s_coordinator);
}

void ActivateRow(NetworkRow row)
{
    const wifi_service::UiState wifi = wifi_service::GetUiState();
    switch (row) {
        case NetworkRow::kWifi:
            wifi_service::SetWifiEnabled(!wifi.wifi_enabled);
            break;
        case NetworkRow::kAutoSwitch: {
            if (!wifi.wifi_enabled) {
                return;
            }
            feature_flags::Flags flags = feature_flags::Get();
            flags.wifi_auto_switch = !flags.wifi_auto_switch;
            (void)feature_flags::Set(flags);
            wifi_service::SetAutoReconnect(flags.wifi_auto_switch);
            break;
        }
        case NetworkRow::kSavedNetwork:
            if (wifi.connected) {
                Toast("Connected");
                return;
            }
            // A scan re-arms the reconnect loop for the saved network.
            if (!wifi.wifi_enabled) {
                wifi_service::SetWifiEnabled(true);
            } else {
                (void)wifi_service::StartNetworkScan();
            }
            Toast("Searching...");
            break;
        case NetworkRow::kAddNetwork:
            if (!wifi.wifi_enabled) {
                wifi_service::SetWifiEnabled(true);
            }
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                s_add_scan_pending = true;
            }
            if (!wifi_service::StartNetworkScan()) {
                // A scan is already running; its result opens the picker.
            }
            Toast("Searching for networks...");
            return;
        case NetworkRow::kAccessPoint:
            wifi_service::SetAccessPointEnabled(!wifi.access_point_mode);
            break;
        case NetworkRow::kServer: {
            std::lock_guard<std::mutex> lock(s_mutex);
            (void)s_coordinator.OpenServerPage();
            break;
        }
        case NetworkRow::kConnectServer:
            Toast("Server support is not available yet");
            return;
        case NetworkRow::kChangeKey:
            (void)ShowTextKeyboard(KeyboardMode::kGeminiKey, "Gemini API key", false);
            return;
        case NetworkRow::kGeminiOnly:
        case NetworkRow::kGeminiKey:
        case NetworkRow::kAccessPointName:
        case NetworkRow::kNone:
        default:
            return;
    }
    (void)SyncFromService(true);
}

void RequestSyncPage()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_open_sync_on_show = true;
}

bool HandleBack()
{
    bool closed = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        closed = s_coordinator.CloseServerPage();
    }
    if (closed) {
        (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
    return closed;
}

bool HandleSelectModalSubmit(int selected_index)
{
    wifi_service::ScannedNetwork network = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_network_modal_active) {
            return false;
        }
        s_network_modal_active = false;
        if (selected_index < 0 || selected_index >= static_cast<int>(s_network_choices.size())) {
            return true;
        }
        network = s_network_choices[static_cast<size_t>(selected_index)];
        s_pending_ssid = network.ssid;
    }
    if (network.IsOpen()) {
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_pending_ssid.clear();
        }
        if (wifi_service::ConnectToNetwork(network.ssid, "", true)) {
            Toast("Connecting...");
        }
        return true;
    }
    (void)ShowTextKeyboard(KeyboardMode::kPassword, "Password for " + network.ssid, true);
    return true;
}

void ClearPendingSelectModal()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_network_modal_active = false;
    s_add_scan_pending = false;
}

footer_runtime::ProjectionState BuildFooterProjectionState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return BuildFooterProjectionStateLocked();
}
page_actions::FocusUpdateOutcome FocusFooterItem(footer_runtime::FooterFocusItem item)
{
    page_actions::FocusUpdateOutcome result = {};
    const page_navigation::NavigationItemRole role =
        FooterRoleForFooterItem(item);
    if (role == page_navigation::NavigationItemRole::kUnknown) {
        return result;
    }

    int old_focus_index = -1;
    int new_focus_index = -1;
    epaper_ui::WifiPageState old_state = {};
    epaper_ui::WifiPageState new_state = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const int focus_index = s_coordinator.navigation_model().IndexOfRole(role);
        if (focus_index < 0) {
            return result;
        }
        old_focus_index = s_coordinator.focus().index();
        old_state = BuildStateLocked();
        if (!s_coordinator.SetFocusIndex(focus_index)) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
        new_state = BuildStateLocked();
    }

    result.handled = true;
    result.apply_page_state = true;
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);    return result;
}

void ResetFocus()
{
    footer_runtime::ProjectionState projection = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.Show();
        if (s_open_sync_on_show) {
            s_open_sync_on_show = false;
            (void)s_coordinator.OpenSyncPage();
        }
        AdvanceInteractionGenerationLocked();
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

esp_err_t SyncFromService(bool request_refresh_if_active)
{
    const NetworkValues values = ReadValues();
    const wifi_service::ScanSnapshot scan = wifi_service::GetScanSnapshot();
    bool open_picker = false;
    epaper_ui::WifiPageState next = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.Refresh(values);
        next = BuildStateLocked();
        if (s_add_scan_pending && (scan.state == wifi_service::ScanState::kComplete ||
                                   scan.state == wifi_service::ScanState::kFailed)) {
            s_add_scan_pending = false;
            open_picker = display_service::GetCurrentScreen() == display_service::ScreenId::kWifi;
        }
    }
    if (open_picker) {
        ShowNetworkPicker(scan);
    }

    // Only drive the panel when what we would render actually differs (every wifi_service
    // event lands here, most of them change nothing on this page).
    const bool changed = !(next == s_last_rendered_state);
    s_last_rendered_state = next;
    if (!changed) {
        return ESP_OK;
    }

    const esp_err_t err =
        request_refresh_if_active
            ? UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial)
            : UpdateDisplayState();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "Network page sync failed: %s", esp_err_to_name(err));
    }
    return err;
}

}  // namespace wifi_page_runtime
