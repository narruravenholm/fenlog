#include "wifi_page_coordinator.h"

#include <algorithm>

#include "qr_encoder.h"

using epaper_ui::SettingsCardAccessory;
using epaper_ui::SettingsCardRow;
using epaper_ui::SettingsCardSection;
using epaper_ui::SettingsCardSectionKind;

namespace {

constexpr const char* kServerGuideUrl = "https://fenlog.narru.dev";

SettingsCardRow Toggle(const char* label, bool on, bool disabled = false)
{
    SettingsCardRow row = {};
    row.label = label;
    row.accessory = SettingsCardAccessory::kToggle;
    row.toggle_on = on;
    row.disabled = disabled;
    return row;
}

bool HasSavedNetwork(const NetworkValues& values)
{
    return values.wifi.has_saved_credentials && !values.wifi.ssid.empty();
}

}  // namespace

WifiPageCoordinator::WifiPageCoordinator()
{
    RebuildRows();
}

void WifiPageCoordinator::RebuildRows()
{
    std::vector<NetworkRow> rows;
    if (page_ == NetworkPage::kServer) {
        rows = {NetworkRow::kGeminiOnly, NetworkRow::kConnectServer, NetworkRow::kGeminiKey,
                NetworkRow::kChangeKey};
    } else if (page_ == NetworkPage::kSync) {
        // Everything needs a server: nothing to focus but the footer.
    } else {
        rows = {NetworkRow::kWifi, NetworkRow::kAutoSwitch};
        if (HasSavedNetwork(values_)) {
            rows.push_back(NetworkRow::kSavedNetwork);
        }
        rows.push_back(NetworkRow::kAddNetwork);
        rows.push_back(NetworkRow::kAccessPoint);
        rows.push_back(NetworkRow::kAccessPointName);
        rows.push_back(NetworkRow::kServer);
    }
    if (rows == rows_) {
        return;
    }
    const NetworkRow focused = FocusedRow();
    rows_ = rows;
    navigation_model_ =
        page_navigation::BuildWifiPageNavigationModel(static_cast<int>(rows_.size()));
    int index = 0;
    const auto it = std::find(rows_.begin(), rows_.end(), focused);
    if (it != rows_.end()) {
        index = static_cast<int>(it - rows_.begin());
    }
    focus_.Configure(navigation_model_.item_count, index);
}

void WifiPageCoordinator::Refresh(const NetworkValues& values)
{
    values_ = values;
    RebuildRows();
}

void WifiPageCoordinator::Show()
{
    page_ = NetworkPage::kNetwork;
    RebuildRows();
    focus_.Configure(navigation_model_.item_count, 0);
}

bool WifiPageCoordinator::OpenSyncPage()
{
    if (page_ == NetworkPage::kSync) {
        return false;
    }
    page_ = NetworkPage::kSync;
    RebuildRows();
    focus_.Configure(navigation_model_.item_count, 0);
    return true;
}

bool WifiPageCoordinator::OpenServerPage()
{
    if (page_ != NetworkPage::kNetwork) {
        return false;
    }
    page_ = NetworkPage::kServer;
    RebuildRows();
    focus_.Configure(navigation_model_.item_count, 0);
    return true;
}

bool WifiPageCoordinator::CloseServerPage()
{
    if (page_ != NetworkPage::kServer) {
        return false;
    }
    page_ = NetworkPage::kNetwork;
    RebuildRows();
    const auto it = std::find(rows_.begin(), rows_.end(), NetworkRow::kServer);
    focus_.Configure(navigation_model_.item_count,
                     it == rows_.end() ? 0 : static_cast<int>(it - rows_.begin()));
    return true;
}

bool WifiPageCoordinator::MoveFocus(int delta)
{
    return delta != 0 && focus_.Move(delta);
}

bool WifiPageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool WifiPageCoordinator::IsRoleFocused(page_navigation::NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

NetworkRow WifiPageCoordinator::FocusedRow() const
{
    const page_navigation::NavigationItemDescriptor* item = navigation_model_.ItemAt(focus_.index());
    if (item == nullptr || item->role != page_navigation::NavigationItemRole::kWifiPageRow ||
        item->item_index < 0 || item->item_index >= static_cast<int>(rows_.size())) {
        return NetworkRow::kNone;
    }
    return rows_[static_cast<size_t>(item->item_index)];
}

epaper_ui::WifiPageState WifiPageCoordinator::BuildState() const
{
    const wifi_service::UiState& wifi = values_.wifi;
    epaper_ui::WifiPageState state = {};
    state.navigation_focus_index = focus_.index();
    state.list.section_gap = 20;
    state.list.compact_toggles = true;
    state.list.scrollbar = true;
    const NetworkRow focused = FocusedRow();
    const auto it = std::find(rows_.begin(), rows_.end(), focused);
    state.list.selected_index =
        it == rows_.end() ? -1 : static_cast<int>(it - rows_.begin());

    if (page_ == NetworkPage::kSync) {
        state.title_text = "Sync";
        const auto off = [](const char* label) {
            return SettingsCardRow{.label = label,
                                   .accessory = SettingsCardAccessory::kToggle,
                                   .disabled = true};
        };
        const auto value = [](const char* label, const char* text) {
            return SettingsCardRow{.label = label, .value = text, .disabled = true};
        };
        SettingsCardSection server = {.title = "Server"};
        server.rows = {off("Save on server"), value("Last sync", "needs a server")};
        state.list.sections.push_back(server);
        SettingsCardSection what = {.title = "What syncs"};
        for (const char* label : {"Notes", "Todos", "Reminders", "Shopping", "Books",
                                  "Article summaries", "Settings backup"}) {
            what.rows.push_back(off(label));
        }
        state.list.sections.push_back(what);
        SettingsCardSection autosync = {.title = "Auto sync"};
        autosync.rows = {value("While unlocked", "every 30 min"),
                         value("On screen change", "if older than 15 min"),
                         value("While locked", "never")};
        state.list.sections.push_back(autosync);
        SettingsCardSection now = {.kind = SettingsCardSectionKind::kButton,
                                   .button_label = "Sync now",
                                   .note = "Gemini key only: everything stays on the device.\n"
                                           "Connect a server in Network to sync.",
                                   .gap_before = 16,
                                   .disabled = true};
        state.list.sections.push_back(now);
        return state;
    }

    if (page_ == NetworkPage::kNetwork) {
        state.title_text = "Network";
        SettingsCardSection wifi_card = {.title = "Wi-Fi"};
        wifi_card.rows.push_back(Toggle("Wi-Fi", wifi.wifi_enabled));
        wifi_card.rows.push_back(Toggle("Switch automatically", values_.auto_switch,
                                        !wifi.wifi_enabled));
        state.list.sections.push_back(wifi_card);

        SettingsCardSection saved = {.title = "Saved \xC2\xB7 tried in this order"};
        if (HasSavedNetwork(values_)) {
            saved.rows.push_back({
                .label = "1  " + wifi.ssid,
                .value = wifi.connected  ? "connected"
                         : wifi.reconnecting ? "connecting"
                                             : "saved",
            });
        }
        saved.rows.push_back(
            {.label = "+ Add network", .accessory = SettingsCardAccessory::kChevron});
        saved.note = "No Wi-Fi? Press Sync on Home to search again.";
        state.list.sections.push_back(saved);

        SettingsCardSection ap = {.title = "Access point"};
        ap.rows.push_back(Toggle("Access point", wifi.access_point_mode));
        ap.rows.push_back({.label = "Name",
                           .value = wifi.ap_ssid.empty() ? "Fenlog-Setup" : wifi.ap_ssid});
        state.list.sections.push_back(ap);

        SettingsCardSection server = {.title = "Server"};
        server.rows.push_back({.label = "Connected to",
                               .value = "No server",
                               .accessory = SettingsCardAccessory::kChevron});
        server.note = "Server adds: transcribe, summaries, tags,\n"
                      "reminders on your phone, articles, updates.";
        state.list.sections.push_back(server);
        return state;
    }

    state.title_text = "Network \xE2\x80\x93 no server";
    state.server_page = true;
    SettingsCardSection ai = {.title = "AI features \xC2\xB7 choose one"};
    ai.rows.push_back({.label = "Gemini key only",
                       .value = values_.gemini_key_set ? "active" : "no key",
                       .sublabel = "transcribe \xE2\x86\x92 Notes, like usual"});
    ai.rows.push_back({.label = "Connect a server",
                       .sublabel = "all features \xC2\xB7 Gemini key not used",
                       .accessory = SettingsCardAccessory::kChevron});
    state.list.sections.push_back(ai);

    SettingsCardSection key = {.title = "Gemini key"};
    key.rows.push_back({.label = "Key",
                        .value = values_.gemini_key_set
                                     ? "set \xC2\xB7 \xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2" +
                                           values_.gemini_key_last4
                                     : "not set"});
    key.rows.push_back({.label = "Change key", .value = "via fenlog.local"});
    state.list.sections.push_back(key);

    SettingsCardSection only = {.title = "With Gemini key only",
                                .kind = SettingsCardSectionKind::kCustom,
                                .custom_height = 184,
                                .custom_border = false,
                                .gap_before = 14};
    state.list.sections.push_back(only);
    // This firmware tags and files recordings with the Gemini key alone, so "Auto tags + topics"
    // is available here (the design marks it as server-only).
    state.key_only_features = {
        {"Transcribe \xE2\x86\x92 Notes", true},
        {"Todos by day (simple)", true},
        {"Auto tags + topics", true},
        {"Alarms on your phone", false},
        {"Articles + sync", false},
        {"Over-the-air updates", false},
    };

    SettingsCardSection guide = {.title = "Set up a server",
                                 .kind = SettingsCardSectionKind::kCustom,
                                 .custom_height = 230};
    state.list.sections.push_back(guide);
    static const qr_encoder::QrMatrix matrix = qr_encoder::Encode(kServerGuideUrl);
    state.guide_qr.size = matrix.size;
    state.guide_qr.modules = matrix.modules;
    state.guide_text = "Scan for the guide:\nFenlog server or host\nyour own (open source\non GitHub).";
    return state;
}
