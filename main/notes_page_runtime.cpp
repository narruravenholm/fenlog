#include "notes_page_runtime.h"

#include <algorithm>
#include <climits>
#include <mutex>
#include <vector>

#include "epaper_ui/notes_page.h"
#include "epaper_ui/select_modal.h"
#include "esp_log.h"
#include "feature_flags.h"
#include "notes_page_coordinator.h"
#include "overlay_runtime.h"
#include "recording_archive_service.h"
#include "shared_page_interactions.h"
#include "topic_service.h"
#include "ui_refresh_runtime.h"

namespace notes_page_runtime {
namespace {

constexpr const char* kTag = "NotesPageRuntime";
constexpr int kItemIndexBits = 16;
constexpr int32_t kItemIndexMask = (1 << kItemIndexBits) - 1;

enum class ItemAction : uint8_t {
    kFollowUp,
    kEditTopics,
    kDelete,
    kClose,
};

std::mutex s_mutex;
NotesPageCoordinator s_coordinator = {};
int32_t s_interaction_generation = 1;

// The item-actions modal is a shared select_modal; track the selection so the app_shell submit
// chain can route it back here, and remember the row->action mapping shown to the user.
bool s_item_actions_pending = false;
SelectedEntrySnapshot s_item_actions_entry = {};
std::vector<ItemAction> s_item_actions = {};
// View details opens another screen, so (like Back) it's deferred: the selection stashes the id
// and app_shell polls ConsumePendingViewDetails() after the submit chain.
std::string s_pending_view_details_id = {};
// "Edit topics" multi-select: recording and the topic id per modal row.
bool s_edit_topics_pending = false;
std::string s_edit_topics_recording_id = {};
std::vector<std::string> s_edit_topics_ids = {};
std::vector<std::string> s_item_topic_ids = {};

void AdvanceInteractionGenerationLocked()
{
    if (s_interaction_generation == INT32_MAX) {
        s_interaction_generation = 1;
    } else {
        ++s_interaction_generation;
    }
}

constexpr page_navigation::NavigationItemSection kGroupSection =
    page_navigation::NavigationItemSection::kNotesPageTimelineGroups;

epaper_ui::NotesPageState BuildStateLocked()
{
    return s_coordinator.BuildState();
}

footer_runtime::ProjectionState BuildFooterProjectionStateLocked()
{
    return shared_page_interactions::BuildTimelineFooterProjectionState(s_coordinator,
                                                                        kGroupSection);
}

bool FooterProjectionChangedForFocusIndexes(int old_focus_index, int new_focus_index)
{
    return shared_page_interactions::TimelineFooterProjectionChanged(
        s_coordinator, old_focus_index, new_focus_index, kGroupSection);
}

}  // namespace

esp_err_t UpdateDisplayState()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return display_service::SetNotesPageState(BuildStateLocked());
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
    return ui_refresh_runtime::Schedule(ui_refresh_runtime::SurfaceKey::kNotesPage,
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
        result = notes_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

notes_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return notes_page_interactions::HandlePrimaryActivate(s_coordinator);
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
        shared_page_interactions::FooterRoleForFooterItem(item);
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
        s_coordinator.ExitItemList();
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
        AdvanceInteractionGenerationLocked();
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

esp_err_t SyncFromArchive(bool request_refresh_if_active)
{
    std::vector<recording_archive_service::RecordingEntry> entries =
        recording_archive_service::ListRecordings();
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.RefreshFromArchive(entries);
    }
    const esp_err_t err =
        request_refresh_if_active
            ? UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial)
            : UpdateDisplayState();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "Notes sync failed: %s", esp_err_to_name(err));
    }
    return err;
}

bool ExitActiveControl()
{
    bool exited = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        // Flat timeline (design): rows are never "entered", so back leaves the page.
        exited = false;
    }
    if (exited) {
        (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
    return exited;
}

SelectedEntrySnapshot GetSelectedEntrySnapshot()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    SelectedEntrySnapshot snapshot = {};
    const NotesPageCoordinator::TimelineEntry* entry = s_coordinator.SelectedEntry();
    if (entry != nullptr) {
        snapshot.valid = true;
        snapshot.recording_id = entry->recording_id;
        snapshot.recording_path = entry->recording_path;
        snapshot.follow_up = entry->follow_up;
        snapshot.follow_up_completed = entry->follow_up_completed;
    }
    return snapshot;
}

void SetEntryFollowUpState(const std::string& recording_id, bool follow_up,
                           bool follow_up_completed)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.SetEntryFollowUpState(recording_id, follow_up, follow_up_completed);
    }
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
}

bool ShowItemActionsModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const NotesPageCoordinator::TimelineEntry* entry = s_coordinator.SelectedEntry();
        if (entry == nullptr) {
            return false;
        }
        s_item_actions_entry = {
            .valid = true,
            .recording_id = entry->recording_id,
            .recording_path = entry->recording_path,
            .follow_up = entry->follow_up,
            .follow_up_completed = entry->follow_up_completed,
        };
        s_item_actions.clear();
        s_item_topic_ids = entry->topic_ids;
        // Design "Notes - open note": full text, "Tag - Today 09:30", then the actions.
        modal.title_text = "Note";
        modal.body_text = entry->full_text;
        modal.meta_text = entry->meta_text;
        modal.items.push_back({entry->follow_up ? "Remove follow-up" : "Follow up"});
        s_item_actions.push_back(ItemAction::kFollowUp);
        modal.items.push_back({"Edit topics"});
        s_item_actions.push_back(ItemAction::kEditTopics);
        modal.items.push_back({"Delete"});
        s_item_actions.push_back(ItemAction::kDelete);
        modal.items.push_back({"Close"});
        s_item_actions.push_back(ItemAction::kClose);
        modal.selected_index = 0;
        s_item_actions_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions_pending = false;
        ESP_LOGW(kTag, "Show item-actions modal failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool HandleItemActionSelection(int selected_index)
{
    ItemAction action = ItemAction::kClose;
    SelectedEntrySnapshot entry = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_item_actions_pending) {
            return false;
        }
        s_item_actions_pending = false;
        entry = s_item_actions_entry;
        if (selected_index < 0 || selected_index >= static_cast<int>(s_item_actions.size())) {
            return true;  // dismissed without a valid selection
        }
        action = s_item_actions[static_cast<size_t>(selected_index)];
    }
    if (!entry.valid) {
        return true;
    }

    switch (action) {
        case ItemAction::kEditTopics:
            ShowEditTopicsModal(entry.recording_id);
            break;
        case ItemAction::kFollowUp: {
            const bool next_follow_up = !entry.follow_up;
            // Optimistic repaint, then persist; revert on failure.
            SetEntryFollowUpState(entry.recording_id, next_follow_up, false);
            if (!recording_archive_service::MarkRecordingFollowUp(entry.recording_id,
                                                                  next_follow_up, false)) {
                SetEntryFollowUpState(entry.recording_id, entry.follow_up,
                                      entry.follow_up_completed);
            }
            break;
        }
        // No explicit SyncFromArchive here (or below): the archive mutators notify
        // subscribers on success, and app_shell's archive handler re-syncs whichever page
        // is on screen -- which is this one, since the action modal opened over it. Syncing
        // again would repeat a full ListRecordings (every entry plus every transcript file,
        // off the SPI bus the panel shares) and repaint identical data twice.
        case ItemAction::kDelete:
            (void)recording_archive_service::DeleteRecording(entry.recording_id);
            break;
        case ItemAction::kClose:
        default:
            break;
    }
    return true;
}

void ShowEditTopicsModal(const std::string& recording_id)
{
    const topic_service::Snapshot snapshot = topic_service::GetSnapshot();
    if (snapshot.topics.empty()) {
        epaper_ui::ToastState toast = {};
        toast.visible = true;
        toast.body_text = "No tags yet - add one with the tag button";
        (void)overlay_runtime::ShowToastForDuration(toast, 2500);
        return;
    }
    std::vector<std::string> current;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        current = s_item_topic_ids;
    }
    epaper_ui::SelectModalState modal = {};
    modal.multi_select = true;
    modal.title_text = "Edit topics";
    std::vector<std::string> order;
    for (const topic_service::Topic& topic : snapshot.topics) {
        const bool checked = std::find(current.begin(), current.end(), topic.id) != current.end();
        modal.items.push_back({.label_text = topic.name, .checked = checked});
        order.push_back(topic.id);
    }
    modal.items.push_back({.label_text = "Close", .is_submit = true});
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_edit_topics_recording_id = recording_id;
        s_edit_topics_ids = std::move(order);
        s_edit_topics_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_edit_topics_pending = false;
        ESP_LOGW(kTag, "Show edit topics modal failed: %s", esp_err_to_name(err));
    }
}

bool HandleTopicsSelectionSubmit(const std::vector<bool>& checked_items)
{
    std::string recording_id;
    std::vector<std::string> order;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_edit_topics_pending) {
            return false;
        }
        s_edit_topics_pending = false;
        recording_id.swap(s_edit_topics_recording_id);
        order.swap(s_edit_topics_ids);
    }
    std::vector<std::string> selected;
    for (size_t index = 0; index < order.size() && index < checked_items.size(); ++index) {
        if (checked_items[index]) {
            selected.push_back(order[index]);
        }
    }
    (void)recording_archive_service::SetRecordingTopics(recording_id, selected);
    return true;
}

bool ShowInfoModal()
{
    epaper_ui::SelectModalState modal = {};
    modal.title_text = "How Notes work";
    modal.body_text =
        feature_flags::ServerConnected()
            ? "- Saved on the day you record them.\n"
              "- The AI adds one tag from your list (Notes > tag icon, or Settings).\n"
              "- No fitting tag? It suggests a new one: dashed border + sparkles.\n"
              "- Open a note for the full text, time and actions."
            : "- Hold the mic and speak: Gemini writes it down, saved on today.\n"
              "- Open a note for the full text, time and actions.\n"
              "- Tag it yourself: open it, then Edit topics.\n"
              "# With a server\n"
              "- The AI tags every note and suggests new tags.";
    modal.items.push_back({"Got it"});
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions.clear();
        s_item_actions.push_back(ItemAction::kClose);
        s_item_actions_entry = {};
        s_item_actions_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions_pending = false;
        return false;
    }
    return true;
}

std::string ConsumePendingViewDetails()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    std::string id;
    id.swap(s_pending_view_details_id);
    return id;
}

}  // namespace notes_page_runtime
