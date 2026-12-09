#include "settings_page_runtime.h"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>

#include "esp_app_desc.h"
#include "storage_service.h"
#include "timezone_service.h"
#include "topic_service.h"
#include "wifi_service.h"

#include "epaper_ui/select_modal.h"
#include "feature_flags.h"
#include "overlay_runtime.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/page_focus_projection.h"
#include "settings_page_coordinator.h"
#include "settings_page_interactions.h"
#include "ui_refresh_runtime.h"

namespace settings_page_runtime {
namespace {

std::mutex s_mutex;
SettingsPageCoordinator s_coordinator = {};
std::atomic<bool> s_pending_show_storage = false;
std::atomic<bool> s_pending_show_todos = false;
std::atomic<bool> s_pending_show_topics = false;
std::atomic<bool> s_pending_show_about = false;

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
                                          page_navigation::NavigationItemSection::kSettingsPageMenu,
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
                                          page_navigation::NavigationItemSection::kSettingsPageMenu,
                                          old_focus_index,
                                          -1,
                                          -1);
    const page_navigation::PageFocusProjection new_projection =
        page_navigation::ProjectPageFocus(s_coordinator.navigation_model(),
                                          page_navigation::NavigationItemSection::kSettingsPageMenu,
                                          new_focus_index,
                                          -1,
                                          -1);
    return FooterItemForSelectedIndex(old_projection.footer_selected_index) !=
           FooterItemForSelectedIndex(new_projection.footer_selected_index);
}

// Right-hand values of the Settings rows (design S60: "HomeNet", "24h · Berlin", "12.4 GB free",
// topic count, "v1.1.0").
SettingsPageCoordinator::Values BuildValues()
{
    SettingsPageCoordinator::Values values = {};
    const wifi_service::UiState wifi = wifi_service::GetUiState();
    values.network = !wifi.wifi_enabled ? "Off" : (wifi.connected ? wifi.ssid : "Not connected");
    values.sync = wifi.connected ? "Sync now" : "Offline";

    const timezone_service::Snapshot tz = timezone_service::GetSnapshot();
    std::string city = tz.settings.location;
    if (city.empty()) {
        city = tz.settings.timezone_name;
        const size_t slash = city.rfind('/');
        if (slash != std::string::npos) {
            city = city.substr(slash + 1);
        }
        for (char& ch : city) {
            if (ch == '_') {
                ch = ' ';
            }
        }
    }
    values.time = city.empty() ? "12h" : "12h · " + city;

    storage_service::StorageStats stats = {};
    if (storage_service::GetStorageStats(&stats) && stats.available) {
        char buffer[24] = {};
        std::snprintf(buffer, sizeof(buffer), "%.1f GB free",
                      static_cast<double>(stats.free_bytes) / (1024.0 * 1024.0 * 1024.0));
        values.storage = buffer;
    } else {
        values.storage = "No SD card";
    }

    int topics = 0;
    for (const topic_service::Topic& topic : topic_service::GetSnapshot().topics) {
        topics += topic.suggested ? 0 : 1;
    }
    values.topics = std::to_string(topics);
    values.about = std::string("v") + esp_app_get_description()->version;
    return values;
}

epaper_ui::SettingsPageState BuildStateLocked()
{
    s_coordinator.SetValues(BuildValues());
    return s_coordinator.BuildState();
}

}  // namespace

esp_err_t UpdateDisplayState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return display_service::SetSettingsPageState(BuildStateLocked());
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
        ui_refresh_runtime::SurfaceKey::kSettingsPage, &UpdateDisplayState, refresh_request);
}

page_actions::FocusMoveOutcome MoveFocus(int delta)
{
    page_actions::FocusMoveOutcome result = {};
    int old_focus_index = -1;
    int new_focus_index = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        old_focus_index = s_coordinator.focus().index();
        result = settings_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }

    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

settings_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return settings_page_interactions::HandlePrimaryActivate(s_coordinator);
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
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const int focus_index = s_coordinator.navigation_model().IndexOfRole(role);
        if (focus_index < 0) {
            return result;
        }
        old_focus_index = s_coordinator.focus().index();
        if (!s_coordinator.SetFocusIndex(focus_index)) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }

    result.handled = true;
    result.apply_page_state = true;
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

void ResetFocus()
{
    footer_runtime::ProjectionState projection = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.Show();
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

void RequestShowStorage()
{
    s_pending_show_storage.store(true, std::memory_order_relaxed);
}

bool ConsumePendingShowStorage()
{
    return s_pending_show_storage.exchange(false, std::memory_order_relaxed);
}

void RequestShowTodos()
{
    s_pending_show_todos.store(true, std::memory_order_relaxed);
}

bool ConsumePendingShowTodos()
{
    return s_pending_show_todos.exchange(false, std::memory_order_relaxed);
}

void RequestShowTopics()
{
    s_pending_show_topics.store(true, std::memory_order_relaxed);
}

bool ConsumePendingShowTopics()
{
    return s_pending_show_topics.exchange(false, std::memory_order_relaxed);
}

void RequestShowAbout()
{
    s_pending_show_about.store(true, std::memory_order_relaxed);
}

bool ConsumePendingShowAbout()
{
    return s_pending_show_about.exchange(false, std::memory_order_relaxed);
}

namespace {
std::atomic<bool> s_features_pending{false};
}  // namespace

void ToggleSounds()
{
    feature_flags::Flags flags = feature_flags::Get();
    flags.sounds = !flags.sounds;
    (void)feature_flags::Set(flags);
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
}

bool ShowFeaturesModal()
{
    const feature_flags::Flags flags = feature_flags::Get();
    epaper_ui::SelectModalState modal = {};
    modal.multi_select = true;
    modal.title_text = "Features";
    // Row order must match HandleFeaturesSubmit. Notes is always on and not listed.
    modal.items.push_back({.label_text = "Todos", .checked = flags.todos});
    modal.items.push_back({.label_text = "Todo alarms", .checked = flags.todo_alarms});
    modal.items.push_back({.label_text = "Shopping", .checked = flags.shopping});
    modal.items.push_back({.label_text = "Follow up", .checked = flags.follow_up});
    modal.items.push_back({.label_text = "Books", .checked = flags.books});
    modal.items.push_back({.label_text = "Suggest new tags", .checked = flags.suggest_tags});
    modal.items.push_back({.label_text = "Done", .is_submit = true});
    // The Archive (done todos, days kept) moved here from the Settings list (design S69).
    modal.items.push_back({.label_text = "Archive settings", .is_submit = true});
    s_features_pending.store(true);
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        s_features_pending.store(false);
        return false;
    }
    return true;
}

bool HandleFeaturesSubmit(const std::vector<bool>& checked_items, int selected_index)
{
    if (!s_features_pending.exchange(false)) {
        return false;
    }
    if (selected_index == 7) {
        RequestShowTodos();
    }
    if (checked_items.size() < 6) {
        return true;
    }
    feature_flags::Flags flags = feature_flags::Get();
    flags.todos = checked_items[0];
    flags.todo_alarms = checked_items[1];
    flags.shopping = checked_items[2];
    flags.follow_up = checked_items[3];
    flags.books = checked_items[4];
    flags.suggest_tags = checked_items[5];
    (void)feature_flags::Set(flags);
    return true;
}

}  // namespace settings_page_runtime
