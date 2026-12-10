#include "todos_page_runtime.h"

#include <climits>
#include <mutex>
#include <vector>

#include "epaper_ui/select_modal.h"
#include "epaper_ui/todos_page.h"
#include "esp_log.h"
#include "feature_flags.h"
#include "overlay_runtime.h"
#include "recording_archive_service.h"
#include "shared_page_interactions.h"
#include "todos_page_coordinator.h"
#include "timeline_format.h"
#include "todo_schedule.h"
#include "topic_edit_runtime.h"
#include "topic_service.h"
#include "ui_refresh_runtime.h"

namespace todos_page_runtime {
namespace {

constexpr const char* kTag = "TodosPageRuntime";
constexpr int kItemIndexBits = 16;
constexpr int32_t kItemIndexMask = (1 << kItemIndexBits) - 1;

enum class ItemAction : uint8_t {
    kEditTopics,
    kFollowUp,
    kComplete,
    kToggleAlarm,
    kSetDayMenu,
    kSetDay,  // + the day offset in s_set_day_offsets
    kClearDay,
    kRestore,
    kDelete,
    kDismissAlarm,
    kClose,
};

// Which popup is up; every one routes back through HandleItemActionSelection.
enum class PendingModal : uint8_t { kNone, kItem, kSetDay, kInfo, kDue };

// Value snapshot of the selected todo, captured under the lock so the modal dispatch can use it
// without re-entering the coordinator.
struct SelectedEntrySnapshot {
    bool valid = false;
    std::string recording_id = {};
    std::string recording_path = {};
    bool follow_up = false;
    bool follow_up_completed = false;
    bool completed = false;
    bool archived = false;
    bool alarm_enabled = false;
    bool alarm_loud = true;
    int alarm_minutes = -1;
    std::vector<std::string> topic_ids = {};
};

std::mutex s_mutex;
TodosPageCoordinator s_coordinator = {};
int32_t s_interaction_generation = 1;

PendingModal s_pending_modal = PendingModal::kNone;
std::vector<int> s_set_day_offsets = {};
bool s_clock_refresh_requested = false;
SelectedEntrySnapshot s_item_actions_entry = {};
std::vector<ItemAction> s_item_actions = {};
std::string s_pending_view_details_id = {};

void AdvanceInteractionGenerationLocked()
{
    if (s_interaction_generation == INT32_MAX) {
        s_interaction_generation = 1;
    } else {
        ++s_interaction_generation;
    }
}

constexpr page_navigation::NavigationItemSection kGroupSection =
    page_navigation::NavigationItemSection::kTodosPageTimelineGroups;

epaper_ui::TodosPageState BuildStateLocked()
{
    if (s_clock_refresh_requested) {
        s_clock_refresh_requested = false;
        s_coordinator.RefreshClock(ReadTodosClock());
    }
    return s_coordinator.BuildState();
}

SelectedEntrySnapshot SnapshotOf(const TodosPageCoordinator::TimelineEntry& entry)
{
    return {
        .valid = true,
        .recording_id = entry.recording_id,
        .recording_path = entry.recording_path,
        .follow_up = entry.follow_up,
        .follow_up_completed = entry.follow_up_completed,
        .completed = entry.completed,
        .archived = entry.archived,
        .alarm_enabled = entry.alarm_enabled,
        .alarm_loud = entry.alarm_loud,
        .alarm_minutes = entry.alarm_minutes,
        .topic_ids = entry.topic_ids,
    };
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
    return display_service::SetTodosPageState(BuildStateLocked());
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
    return ui_refresh_runtime::Schedule(ui_refresh_runtime::SurfaceKey::kTodosPage,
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
        result = todos_page_interactions::HandleMoveFocus(s_coordinator, delta);
        if (!result.handled) {
            return result;
        }
        new_focus_index = s_coordinator.focus().index();
    }
    result.sync_footer_projection =
        FooterProjectionChangedForFocusIndexes(old_focus_index, new_focus_index);
    return result;
}

todos_page_interactions::ActivateResult ActivateFocusedItem()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return todos_page_interactions::HandlePrimaryActivate(s_coordinator);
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
        s_coordinator.ResetToTimeline();
        projection = BuildFooterProjectionStateLocked();
    }
    footer_runtime::SetProjectionState(projection);
}

esp_err_t SyncFromArchive(bool request_refresh_if_active)
{
    std::vector<recording_archive_service::RecordingEntry> entries =
        recording_archive_service::ListRecordings();
    const TodosClock clock = ReadTodosClock();
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.RefreshFromArchive(entries, clock);
    }
    const esp_err_t err =
        request_refresh_if_active
            ? UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial)
            : UpdateDisplayState();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(kTag, "Todos sync failed: %s", esp_err_to_name(err));
    }
    return err;
}

namespace {

void SyncFooterLayout()
{
    footer_runtime::LayoutState layout = footer_runtime::GetLayoutState();
    layout.archive_active = IsArchiveView();
    footer_runtime::SetLayoutState(layout);
    footer_runtime::SetProjectionState(BuildFooterProjectionState());
    (void)footer_runtime::UpdateDisplayStateAndRequestRefresh(
        display_service::RefreshMode::kPartial);
}

void SetPendingLocked(PendingModal kind)
{
    s_pending_modal = kind;
}

bool PresentModal(const epaper_ui::SelectModalState& modal)
{
    const esp_err_t err = overlay_runtime::ShowSelectModal(modal);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_pending_modal = PendingModal::kNone;
        ESP_LOGW(kTag, "Show todos modal failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

std::string AlarmLine(const SelectedEntrySnapshot& entry)
{
    if (entry.alarm_minutes < 0) {
        return {};
    }
    return todo_schedule::FormatTime(entry.alarm_minutes, true) + " · alarm " +
           (entry.alarm_enabled ? (entry.alarm_loud ? "on, loud" : "on, quiet") : "off");
}

std::string DayLabel(const std::string& planned_date, const TodosClock& clock)
{
    if (planned_date.empty()) {
        return "No day yet";
    }
    todo_schedule::Date today = {};
    todo_schedule::Date day = {};
    if (todo_schedule::ParseIsoDate(clock.today, &today) &&
        todo_schedule::ParseIsoDate(planned_date, &day)) {
        const int delta = todo_schedule::DaysBetween(today, day);
        if (delta == 0) {
            return "Today";
        }
        if (delta == 1) {
            return "Tomorrow";
        }
    }
    return timeline_format::FormatDateLabel(planned_date);
}

void AddAction(epaper_ui::SelectModalState* modal, const char* label, ItemAction action)
{
    modal->items.push_back({label});
    s_item_actions.push_back(action);
}

}  // namespace

bool IsArchiveView()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_coordinator.view_mode() == TodosPageViewMode::kArchived;
}

void ToggleArchiveView()
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.ToggleArchiveView();
    }
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    SyncFooterLayout();
}

void RequestClockRefresh()
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_clock_refresh_requested = true;
    }
    if (display_service::GetCurrentScreen() == display_service::ScreenId::kTodos) {
        (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
}

bool ExitActiveControl()
{
    bool exited = false;
    bool left_archive = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        // Flat timeline (design): rows are never "entered", so back leaves the page.
        exited = false;
        if (!exited && s_coordinator.view_mode() == TodosPageViewMode::kArchived) {
            s_coordinator.ToggleArchiveView();
            exited = left_archive = true;
        }
    }
    if (exited) {
        (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
    }
    if (left_archive) {
        SyncFooterLayout();
    }
    return exited;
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

void SetEntryChecked(const std::string& recording_id, bool checked)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_coordinator.SetEntryChecked(recording_id, checked);
    }
    (void)UpdateDisplayStateAndRequestRefresh(display_service::RefreshMode::kPartial);
}

bool ShowInfoModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions.clear();
        modal.title_text = "How Todos work";
        const std::string done_line =
            "- Done = grey. Archived after 1 day, deleted for good after " +
            std::to_string(recording_archive_service::GetArchiveKeepDays()) + " days.";
        modal.body_text =
            feature_flags::ServerConnected()
                ? "- Say the day: \"tomorrow buy milk and vacuum\" = 2 todos for tomorrow.\n"
                  "- Say \"remind me at 2 pm\" = alarm. Say \"quiet\" for no sound.\n"
                  "- Loud or quiet per todo. Alarm on/off anytime in the todo popup.\n"
                  "- No day found -> Unsorted. Open it and set the day by voice.\n" +
                      done_line
                : "- Hold the mic and speak: the todo lands in Unsorted.\n"
                  "- Open it and pick Set day to plan it.\n" +
                      done_line +
                      "\n# With a server\n"
                      "- Say the day and time (\"tomorrow at 2 pm\") and it is planned "
                      "for you.";
        AddAction(&modal, "Got it", ItemAction::kClose);
        SetPendingLocked(PendingModal::kInfo);
    }
    return PresentModal(modal);
}

bool ShowDueAlarmModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const TodosPageCoordinator::TimelineEntry* entry = s_coordinator.DueCardEntry();
        if (entry == nullptr) {
            return false;
        }
        s_item_actions_entry = SnapshotOf(*entry);
        s_item_actions.clear();
        modal.title_text = "Alarm due";
        modal.body_text = entry->title;
        modal.meta_text = AlarmLine(s_item_actions_entry);
        AddAction(&modal, "Done", ItemAction::kComplete);
        AddAction(&modal, "Dismiss alarm", ItemAction::kDismissAlarm);
        AddAction(&modal, "Close", ItemAction::kClose);
        SetPendingLocked(PendingModal::kDue);
    }
    return PresentModal(modal);
}

bool ShowItemActionsModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const TodosPageCoordinator::TimelineEntry* entry = s_coordinator.SelectedEntry();
        if (entry == nullptr) {
            return false;
        }
        s_item_actions_entry = SnapshotOf(*entry);
        s_item_actions.clear();
        const TodosClock clock = ReadTodosClock();
        modal.body_text = entry->title;

        if (entry->archived) {
            modal.title_text = "Archived todo";
            const int keep = recording_archive_service::GetArchiveKeepDays();
            modal.meta_text = entry->item.header.time_text.empty()
                                  ? "Kept " + std::to_string(keep) + " days"
                                  : entry->item.header.time_text;
            AddAction(&modal, "Restore", ItemAction::kRestore);
            AddAction(&modal, "Delete now", ItemAction::kDelete);
            AddAction(&modal, "Close", ItemAction::kClose);
        } else {
            modal.title_text = "Todo";
            std::string meta = DayLabel(entry->planned_date, clock);
            const std::string alarm = AlarmLine(s_item_actions_entry);
            if (!alarm.empty()) {
                meta += " " + alarm;
            }
            modal.meta_text = meta;
            if (entry->planned_date.empty()) {
                AddAction(&modal, "Set day", ItemAction::kSetDayMenu);
            }
            AddAction(&modal, entry->completed ? "Mark not done" : "Complete",
                      ItemAction::kComplete);
            AddAction(&modal, entry->follow_up ? "Remove follow-up" : "Follow up",
                      ItemAction::kFollowUp);
            if (entry->alarm_minutes >= 0) {
                AddAction(&modal, entry->alarm_enabled ? "Alarm off" : "Alarm on",
                          ItemAction::kToggleAlarm);
            }
            if (!entry->planned_date.empty()) {
                AddAction(&modal, "Change day", ItemAction::kSetDayMenu);
            }
            AddAction(&modal, "Edit topics", ItemAction::kEditTopics);
            AddAction(&modal, "Delete", ItemAction::kDelete);
            AddAction(&modal, "Close", ItemAction::kClose);
        }
        modal.selected_index = 0;
        SetPendingLocked(PendingModal::kItem);
    }
    return PresentModal(modal);
}

namespace {

bool ShowSetDayModal()
{
    epaper_ui::SelectModalState modal = {};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_item_actions.clear();
        s_set_day_offsets.clear();
        modal.title_text = "Set day";
        const TodosClock clock = ReadTodosClock();
        todo_schedule::Date today = {};
        const bool have_today = todo_schedule::ParseIsoDate(clock.today, &today);
        static const char* const kWeekdays[] = {"Monday", "Tuesday", "Wednesday", "Thursday",
                                                "Friday", "Saturday", "Sunday"};
        const auto add_day = [&](const std::string& label, int offset) {
            modal.items.push_back({label});
            s_item_actions.push_back(ItemAction::kSetDay);
            s_set_day_offsets.push_back(offset);
        };
        add_day("Today", 0);
        add_day("Tomorrow", 1);
        if (have_today) {
            for (int offset = 2; offset <= 3; ++offset) {
                add_day(kWeekdays[todo_schedule::Weekday(todo_schedule::AddDays(today, offset))],
                        offset);
            }
        }
        add_day("Next week", 7);
        if (!s_item_actions_entry.recording_id.empty()) {
            modal.items.push_back({"No day"});
            s_item_actions.push_back(ItemAction::kClearDay);
            s_set_day_offsets.push_back(-1);
        }
        modal.items.push_back({"Close"});
        s_item_actions.push_back(ItemAction::kClose);
        s_set_day_offsets.push_back(-1);
        SetPendingLocked(PendingModal::kSetDay);
    }
    return PresentModal(modal);
}

}  // namespace

bool HandleItemActionSelection(int selected_index)
{
    ItemAction action = ItemAction::kClose;
    SelectedEntrySnapshot entry = {};
    int day_offset = -1;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_pending_modal == PendingModal::kNone) {
            return false;
        }
        s_pending_modal = PendingModal::kNone;
        entry = s_item_actions_entry;
        if (selected_index < 0 || selected_index >= static_cast<int>(s_item_actions.size())) {
            return true;  // dismissed without a valid selection
        }
        action = s_item_actions[static_cast<size_t>(selected_index)];
        if (action == ItemAction::kSetDay &&
            selected_index < static_cast<int>(s_set_day_offsets.size())) {
            day_offset = s_set_day_offsets[static_cast<size_t>(selected_index)];
        }
    }
    if (!entry.valid && action != ItemAction::kClose) {
        return true;
    }

    // No explicit SyncFromArchive after persisting: every archive mutation notifies, and
    // app_shell's archive handler re-syncs the on-screen page (this one) -- syncing here too would
    // repeat a full ListRecordings and repaint identical data.
    switch (action) {
        case ItemAction::kEditTopics:
            (void)topic_edit_runtime::Show(entry.recording_id, entry.topic_ids,
                                           topic_service::Section::kTodos);
            break;
        case ItemAction::kFollowUp: {
            const bool next_follow_up = !entry.follow_up;
            SetEntryFollowUpState(entry.recording_id, next_follow_up, false);
            if (!recording_archive_service::MarkRecordingFollowUp(entry.recording_id,
                                                                  next_follow_up, false)) {
                SetEntryFollowUpState(entry.recording_id, entry.follow_up,
                                      entry.follow_up_completed);
            }
            break;
        }
        case ItemAction::kComplete: {
            const bool next_completed = !entry.completed;
            SetEntryChecked(entry.recording_id, next_completed);
            if (!recording_archive_service::MarkRecordingCompleted(entry.recording_id,
                                                                   next_completed)) {
                SetEntryChecked(entry.recording_id, entry.completed);
            }
            break;
        }
        case ItemAction::kToggleAlarm:
            (void)recording_archive_service::SetTodoAlarm(entry.recording_id,
                                                          !entry.alarm_enabled, entry.alarm_loud);
            break;
        case ItemAction::kDismissAlarm:
            (void)recording_archive_service::DismissTodoAlarm(entry.recording_id);
            break;
        case ItemAction::kSetDayMenu:
            (void)ShowSetDayModal();
            break;
        case ItemAction::kSetDay: {
            todo_schedule::Date today = {};
            if (day_offset >= 0 && todo_schedule::ParseIsoDate(ReadTodosClock().today, &today)) {
                (void)recording_archive_service::SetTodoPlannedDate(
                    entry.recording_id,
                    todo_schedule::FormatIsoDate(todo_schedule::AddDays(today, day_offset)));
            }
            break;
        }
        case ItemAction::kClearDay:
            (void)recording_archive_service::SetTodoPlannedDate(entry.recording_id, "");
            break;
        case ItemAction::kRestore:
            (void)recording_archive_service::MarkRecordingArchived(entry.recording_id, false);
            break;
        case ItemAction::kDelete:
            (void)recording_archive_service::DeleteRecording(entry.recording_id);
            break;
        case ItemAction::kClose:
        default:
            break;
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

}  // namespace todos_page_runtime
