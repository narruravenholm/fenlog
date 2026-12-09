#ifndef TODOS_PAGE_RUNTIME_H_
#define TODOS_PAGE_RUNTIME_H_

#include <string>

#include "app_interaction_target.h"
#include "display_service.h"
#include "esp_err.h"
#include "footer_runtime.h"
#include "page_action_result.h"
#include "todos_page_interactions.h"

namespace todos_page_runtime {

esp_err_t UpdateDisplayState();
esp_err_t UpdateDisplayStateAndRequestRefresh(
    display_service::RefreshMode refresh_mode = display_service::RefreshMode::kPartial);
esp_err_t UpdateDisplayStateAndRequestRefresh(
    const display_service::RefreshRequest& refresh_request);

page_actions::FocusMoveOutcome MoveFocus(int delta);
todos_page_interactions::ActivateResult ActivateFocusedItem();

footer_runtime::ProjectionState BuildFooterProjectionState();
page_actions::FocusUpdateOutcome FocusFooterItem(footer_runtime::FooterFocusItem item);
void ResetFocus();

// Load the archive (SD read) and (re)build the timeline. Call on page entry / after mutations.
esp_err_t SyncFromArchive(bool request_refresh_if_active);

// Footer Archive button: switch between the timeline and the archive view (cached data, no SD
// read), then repaint the page and the footer (the Archive button reads "on" in the archive).
void ToggleArchiveView();
bool IsArchiveView();

// Footer Info button: "How Todos work" card.
bool ShowInfoModal();
// Due card: the latest due alarm's popup (Done / Snooze 10 min / Dismiss alarm).
bool ShowDueAlarmModal();

// Alarm watcher hook (any task): re-evaluate day labels + due alarms against the clock and
// repaint if Todos is on screen. The rebuild runs inside the refresh worker, not the caller.
void RequestClockRefresh();

// Leave an entered item list (back gesture); from the archive view, return to the timeline.
// Returns true if something changed.
bool ExitActiveControl();

// Open the popup for the selected todo. Timeline todo: Complete / Follow up / Alarm on|off /
// Delete (+ "Set day" when it has none); archived: Restore / Delete now. Returns true if shown.
bool ShowItemActionsModal();
// Dispatch the selection of any Todos popup (item, set-day, info, due alarm). Returns true if
// one was pending (so the shared submit chain in app_shell stops here).
bool HandleItemActionSelection(int selected_index);
// The recording id whose details were requested via the modal (deferred so app_shell opens the
// Details screen after input dispatch returns). Empty when none is pending.
std::string ConsumePendingViewDetails();

// Optimistically reflect a follow-up / completion change from the modal and repaint.
void SetEntryFollowUpState(const std::string& recording_id, bool follow_up,
                           bool follow_up_completed);
void SetEntryChecked(const std::string& recording_id, bool checked);

}  // namespace todos_page_runtime

#endif  // TODOS_PAGE_RUNTIME_H_
