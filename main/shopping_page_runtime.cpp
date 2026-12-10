#include "shopping_page_runtime.h"

#include <climits>
#include <ctime>
#include <mutex>
#include <vector>

#include "epaper_ui/notes_page.h"
#include "epaper_ui/select_modal.h"
#include "esp_log.h"
#include "feature_flags.h"
#include "shopping_page_coordinator.h"
#include "overlay_runtime.h"
#include "recording_archive_service.h"
#include "shared_page_interactions.h"
#include "ui_refresh_runtime.h"

namespace shopping_page_runtime {
namespace {

constexpr const char* kTag = "ShoppingPageRuntime";
constexpr int kItemIndexBits = 16;
constexpr int32_t kItemIndexMask = (1 << kItemIndexBits) - 1;


std::mutex s_mutex;
ShoppingPageCoordinator s_coordinator = {};
int32_t s_interaction_generation = 1;

// Info popup is a shared select_modal; true while it is open so its submit is routed here.
bool s_info_pending = false;

void AdvanceInteractionGenerationLocked()
{
    if (s_interaction_generation == INT32_MAX) {
        s_interaction_generation = 1;
    } else {
        ++s_interaction_generation;
    }
}

constexpr page_navigation::NavigationItemSection kGroupSection =
    page_navigation::NavigationItemSection::kShoppingPageTimelineGroups;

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
    return display_service::SetShoppingPageState(BuildStateLocked());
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
    return ui_refresh_runtime::Schedule(ui_refresh_runtime::SurfaceKey::kShoppingPage,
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
        result = shopping_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

shopping_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return shopping_page_interactions::HandlePrimaryActivate(s_coordinator);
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
    // Ticked more than a day ago: delete for good (design "removed after 1 day").
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    bool purged = false;
    for (const recording_archive_service::RecordingEntry& entry : entries) {
        if (ShoppingPageCoordinator::IsExpired(entry, now)) {
            purged = recording_archive_service::DeleteRecording(entry.recording_id) || purged;
        }
    }
    if (purged) {
        entries = recording_archive_service::ListRecordings();
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.RefreshFromArchive(entries);
    }
    const esp_err_t err =
        request_refresh_if_active
            ? UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial)
            : UpdateDisplayState();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "Shopping sync failed: %s", esp_err_to_name(err));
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

bool ToggleSelectedItem()
{
    std::string recording_id;
    bool next = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const ShoppingPageCoordinator::TimelineEntry* entry = s_coordinator.SelectedEntry();
        if (entry == nullptr) {
            return false;
        }
        recording_id = entry->recording_id;
        next = !entry->completed;
        s_coordinator.SetEntryChecked(recording_id, next);
    }
    // Optimistic repaint, then persist; revert on failure. The archive notification re-syncs the
    // list afterwards (re-sorting ticked items to the bottom).
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    if (!recording_archive_service::MarkRecordingCompleted(recording_id, next)) {
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_coordinator.SetEntryChecked(recording_id, !next);
        }
        (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
    return true;
}

bool ShowInfoModal()
{
    epaper_ui::SelectModalState modal = {};
    modal.title_text = "How Shopping works";
    modal.body_text =
        feature_flags::ServerConnected()
            ? "- Say \"add oat milk\" \xE2\x80\x93 the AI files it under the right category.\n"
              "- Categories are made by the AI. Change them with the tag button.\n"
              "- Ticked items are greyed and removed after 1 day."
            : "- Hold the mic and say what to buy: it is added to the list.\n"
              "- Select an item to tick it off. Ticked items are greyed and removed "
              "after 1 day.\n"
              "# With a server\n"
              "- The AI files every item under the right category.";
    modal.items.push_back({"Got it"});
    modal.top_y = 120;  // design S95i
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_info_pending = true;
    }
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_info_pending = false;
        return false;
    }
    return true;
}

bool HandleItemActionSelection(int)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_info_pending) {
        return false;
    }
    s_info_pending = false;
    return true;
}

}  // namespace shopping_page_runtime
