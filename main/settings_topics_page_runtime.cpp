#include "settings_topics_page_runtime.h"

#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "esp_log.h"
#include "overlay_runtime.h"
#include "recording_archive_service.h"
#include "recording_session_service.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/page_focus_projection.h"
#include "settings_topics_page_coordinator.h"
#include "topic_service.h"
#include "ui_refresh_runtime.h"

namespace settings_topics_page_runtime {
namespace {

constexpr const char* kTag = "SettingsTopicsPageRuntime";

enum class ItemAction : uint8_t {
    kRename,
    kDelete,
    kClose,
    kKeep,          // suggested -> used
    kRemove,        // suggested -> deleted now
    kKeepUsing,     // pending delete -> used again
    kPendingDelete, // used -> pending delete (gone after a day)
};

enum class KeyboardMode : uint8_t {
    kNone,
    kNewTopic,
    kRenameTopic,
};

std::mutex s_mutex;
SettingsTopicsPageCoordinator s_coordinator = {};
bool s_item_actions_pending = false;
std::string s_item_actions_topic_id;
std::string s_item_actions_topic_name;
std::vector<ItemAction> s_item_actions;
std::string s_pending_delete_topic_id;
KeyboardMode s_keyboard_mode = KeyboardMode::kNone;
std::string s_rename_topic_id;

int CurrentTopicCount()
{
    return static_cast<int>(topic_service::GetSnapshot().topics.size());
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
    const page_navigation::PageFocusProjection projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        s_coordinator.focus().index(), -1, -1);
    footer_runtime::ProjectionState state = {};
    state.focused_item = FooterItemForSelectedIndex(projection.footer_selected_index);
    return state;
}

bool FooterProjectionChangedForFocusIndexes(int old_focus_index, int new_focus_index)
{
    const page_navigation::PageFocusProjection old_projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        old_focus_index, -1, -1);
    const page_navigation::PageFocusProjection new_projection = page_navigation::ProjectPageFocus(
        s_coordinator.navigation_model(), page_navigation::NavigationItemSection::kNone,
        new_focus_index, -1, -1);
    return FooterItemForSelectedIndex(old_projection.footer_selected_index) !=
           FooterItemForSelectedIndex(new_projection.footer_selected_index);
}

epaper_ui::SettingsTopicsPageState BuildStateLocked()
{
    return s_coordinator.BuildState(topic_service::GetSnapshot());
}

void KeyboardStateChanged(const epaper_ui::KeyboardState& keyboard_state,
                          epaper_ui::KeyboardIntent intent, void*)
{
    if (intent == epaper_ui::KeyboardIntent::kSubmit) {
        const std::string& text = keyboard_state.input.value_text;
        if (s_keyboard_mode == KeyboardMode::kNewTopic) {
            (void)topic_service::Create(text);
        } else if (s_keyboard_mode == KeyboardMode::kRenameTopic) {
            (void)topic_service::Rename(s_rename_topic_id, text);
        }
    }
    if (intent == epaper_ui::KeyboardIntent::kSubmit ||
        intent == epaper_ui::KeyboardIntent::kDismiss) {
        s_keyboard_mode = KeyboardMode::kNone;
        s_rename_topic_id.clear();
        // topic_service::Create/Rename fire an event on success; app_shell's handler calls
        // SyncFromTopicService, which repaints this page since it's the one on screen. No
        // separate repaint needed here even on success.
        (void)overlay_runtime::DismissKeyboard();
    }
}

esp_err_t ShowRenameKeyboard(const std::string& topic_id, const std::string& current_name)
{
    epaper_ui::KeyboardState keyboard_state = {};
    keyboard_state.visible = true;
    keyboard_state.input.label_text = "Rename topic";
    keyboard_state.input.value_text = current_name;
    keyboard_state.input.focused = true;
    keyboard_state.input.active = true;
    keyboard_state.layout = epaper_ui::KeyboardLayoutKind::kLettersLower;
    keyboard_state.selected_key_index = 0;
    keyboard_state.shift_locked = false;
    s_keyboard_mode = KeyboardMode::kRenameTopic;
    s_rename_topic_id = topic_id;
    return overlay_runtime::ShowKeyboard(keyboard_state, &KeyboardStateChanged, nullptr);
}

}  // namespace

esp_err_t UpdateDisplayState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return display_service::SetSettingsTopicsPageState(BuildStateLocked());
}

esp_err_t UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode refresh_mode)
{
    return UpdateDisplayStateAndRequestRefresh(
        display_service::RefreshRequest{.refresh_mode = refresh_mode});
}

esp_err_t UpdateDisplayStateAndRequestRefresh(
    const display_service::RefreshRequest& refresh_request)
{
    return ui_refresh_runtime::Schedule(ui_refresh_runtime::SurfaceKey::kSettingsTopicsPage,
                                        &UpdateDisplayState, refresh_request);
}

page_actions::FocusMoveOutcome MoveFocus(int delta)
{
    page_actions::FocusMoveOutcome result = {};
    int old_focus_index = -1;
    int new_focus_index = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        old_focus_index = s_coordinator.focus().index();
        result = settings_topics_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }

    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

settings_topics_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return settings_topics_page_interactions::HandlePrimaryActivate(s_coordinator);
}

footer_runtime::ProjectionState BuildFooterProjectionState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return BuildFooterProjectionStateLocked();
}

page_actions::FocusUpdateOutcome FocusFooterItem(footer_runtime::FooterFocusItem item)
{
    page_actions::FocusUpdateOutcome result = {};
    const page_navigation::NavigationItemRole role = FooterRoleForFooterItem(item);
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
        s_coordinator.Show(CurrentTopicCount());
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

esp_err_t SyncFromTopicService(bool request_refresh_if_active)
{
    // Pending deletes older than a day go for good (C4), then count entries per tag.
    (void)topic_service::PurgeExpiredPendingDeletes(static_cast<int64_t>(std::time(nullptr)));
    std::map<std::string, int> counts;
    for (const recording_archive_service::RecordingEntry& entry :
         recording_archive_service::ListRecordings()) {
        for (const std::string& id : entry.metadata.topic_ids) {
            ++counts[id];
        }
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.SetEntryCounts(std::move(counts));
        s_coordinator.Sync(CurrentTopicCount());
    }
    const bool active =
        display_service::GetCurrentScreen() == display_service::ScreenId::kSettingsTopics;
    if (request_refresh_if_active && active) {
        return UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
    return UpdateDisplayState();
}

bool ShowItemActionsModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const int index = s_coordinator.FocusedTopicIndex();
        const topic_service::Snapshot snapshot = topic_service::GetSnapshot();
        if (index < 0 || index >= static_cast<int>(snapshot.topics.size())) {
            return false;
        }
        const topic_service::Topic& topic = snapshot.topics[static_cast<size_t>(index)];
        s_item_actions_topic_id = topic.id;
        s_item_actions_topic_name = topic.name;
        s_item_actions.clear();
        modal.title_text = s_item_actions_topic_name;
        const auto add = [&modal](const char* label, ItemAction action) {
            modal.items.push_back({label});
            s_item_actions.push_back(action);
        };
        // Design "topic suggested" / "topic pending delete" popups; safe choice first.
        if (topic.suggested) {
            modal.meta_text = "Suggested by the AI";
            modal.body_text = "Keep = the AI uses it from now on.";
            add("Keep", ItemAction::kKeep);
            add("Remove", ItemAction::kRemove);
        } else if (topic.pending_delete_since > 0) {
            modal.meta_text = "Pending delete";
            modal.body_text = "Deleted a day after you chose it; its entries lose this tag.";
            add("Keep using", ItemAction::kKeepUsing);
            add("Delete now", ItemAction::kDelete);
        } else {
            modal.meta_text = "Used by the AI";
            modal.body_text = "Pending delete: the AI stops using it now, it is gone in a day.";
            add("Keep using", ItemAction::kClose);
            add("Rename", ItemAction::kRename);
            add("Pending delete", ItemAction::kPendingDelete);
        }
        modal.selected_index = 0;
        s_item_actions_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions_pending = false;
        ESP_LOGW(kTag, "Show topic actions modal failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool HandleItemActionSelection(int selected_index)
{
    ItemAction action = ItemAction::kClose;
    std::string topic_id;
    std::string topic_name;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_item_actions_pending) {
            return false;
        }
        s_item_actions_pending = false;
        topic_id = s_item_actions_topic_id;
        topic_name = s_item_actions_topic_name;
        if (selected_index < 0 || selected_index >= static_cast<int>(s_item_actions.size())) {
            return true;  // dismissed without a valid selection
        }
        action = s_item_actions[static_cast<size_t>(selected_index)];
    }
    if (topic_id.empty()) {
        return true;
    }

    switch (action) {
        case ItemAction::kRename:
            (void)ShowRenameKeyboard(topic_id, topic_name);
            break;
        case ItemAction::kDelete: {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_pending_delete_topic_id = topic_id;
            const esp_err_t err = overlay_runtime::ShowTopicsModalConfirmDelete();
            if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
                ESP_LOGW(kTag, "Show topics delete-confirm modal failed: %s",
                         esp_err_to_name(err));
                s_pending_delete_topic_id.clear();
            }
            break;
        }
        case ItemAction::kKeep:
        case ItemAction::kKeepUsing:
            (void)topic_service::SetState(topic_id, false, 0);
            break;
        case ItemAction::kRemove:
            (void)topic_service::Delete(topic_id);
            break;
        case ItemAction::kPendingDelete:
            (void)topic_service::SetState(topic_id, false,
                                          static_cast<int64_t>(std::time(nullptr)));
            break;
        case ItemAction::kClose:
        default:
            break;
    }
    return true;
}

void HandleNewTopicActivated()
{
    // "+ Add by voice": the next recording becomes a tag (transcribed and shortened to a name)
    // instead of a note.
    recording_session_service::ArmTopicCapture();
    epaper_ui::ToastState toast = {};
    toast.visible = true;
    toast.body_text = "Hold the mic and say the tag";
    (void)overlay_runtime::ShowToastForDuration(toast, 2500);
}

[[maybe_unused]] void ShowNewTopicKeyboard()
{
    epaper_ui::KeyboardState keyboard_state = {};
    keyboard_state.visible = true;
    keyboard_state.input.label_text = "New topic";
    keyboard_state.input.placeholder_text = "Topic name";
    keyboard_state.input.focused = true;
    keyboard_state.input.active = true;
    keyboard_state.layout = epaper_ui::KeyboardLayoutKind::kLettersLower;
    keyboard_state.selected_key_index = 0;
    keyboard_state.shift_locked = false;
    s_keyboard_mode = KeyboardMode::kNewTopic;
    s_rename_topic_id.clear();
    (void)overlay_runtime::ShowKeyboard(keyboard_state, &KeyboardStateChanged, nullptr);
}

bool DeleteConfirmedTopic()
{
    std::string topic_id;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        topic_id.swap(s_pending_delete_topic_id);
    }
    if (topic_id.empty()) {
        return false;
    }
    return topic_service::Delete(topic_id);
}

}  // namespace settings_topics_page_runtime
