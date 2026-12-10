#ifndef TODOS_PAGE_COORDINATOR_H_
#define TODOS_PAGE_COORDINATOR_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/todos_page.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"
#include "recording_archive_service.h"
#include "timeline_group_focus.h"

// Owns the Todos timeline's data + focus. Todos are grouped by their *planned* day (Today,
// Tomorrow, later days, then Unsorted for todos with no day), not by recording day. Todos with an
// alarm show its time; a due alarm adds a black card above the timeline (its own focus target).
// The footer's Archive button switches to the archive view: archived todos with "deletes in N
// days". The date-chip/item focus state machine is the shared TimelineGroupFocus.
enum class TodosPageViewMode : uint8_t { kActive, kArchived };

// "Now" as the page sees it. Passed in (not read inside) so the grouping is testable and a whole
// rebuild uses one consistent clock reading.
struct TodosClock {
    std::string today = {};  // "YYYY-MM-DD", empty when the clock is not set yet
    int minutes_now = 0;     // minutes after local midnight
    int64_t unix_now = 0;
};

TodosClock ReadTodosClock();

class TodosPageCoordinator {
public:
    struct TimelineEntry {
        epaper_ui::ListItemState item = {};
        std::string recording_id = {};
        std::string recording_path = {};
        std::string title = {};
        std::string planned_date = {};
        bool has_audio_file = false;
        bool follow_up = false;
        bool follow_up_completed = false;
        bool completed = false;
        bool archived = false;
        int alarm_minutes = -1;
        bool alarm_enabled = false;
        bool alarm_loud = true;
        std::vector<std::string> topic_ids = {};
    };
    using TimelineGroup = TimelineGroupFocus<TimelineEntry>::Group;

    // The alarms that are due right now (time reached, not done, not dismissed).
    struct DueAlarm {
        std::string recording_id = {};
        std::string title = {};
        int alarm_minutes = -1;
        bool alarm_loud = true;
    };

    TodosPageCoordinator();

    void Show(const std::vector<recording_archive_service::RecordingEntry>& recordings,
              const TodosClock& clock);
    void RefreshFromArchive(const std::vector<recording_archive_service::RecordingEntry>& recordings,
                            const TodosClock& clock);
    // Re-evaluate day labels / due alarms against a new clock reading, without an SD read.
    void RefreshClock(const TodosClock& clock)
    {
        clock_ = clock;
        Rebuild(true);
    }
    TodosPageViewMode view_mode() const { return view_mode_; }
    // Footer Archive button: switches between the timeline and the archive view.
    void ToggleArchiveView();
    // Page entry: back to the timeline with focus on its first target (the due card if any).
    void ResetToTimeline()
    {
        view_mode_ = TodosPageViewMode::kActive;
        Rebuild(false);
    }

    bool MoveFocus(int delta) { return focus_.MoveFocus(delta); }
    bool SetFocusIndex(int index) { return focus_.SetFocusIndex(index); }
    bool EnterFocusedGroup() { return focus_.EnterFocusedGroup(); }
    bool ExitItemList() { return focus_.ExitItemList(); }
    bool FocusGroupChip(int group_index) { return focus_.FocusGroupChip(group_index); }
    bool EnterGroupItem(int group_index, int item_index)
    {
        return focus_.EnterGroupItem(group_index, item_index);
    }
    bool FocusRecording(const std::string& recording_id, bool activate_item_list)
    {
        return focus_.FocusRecording(recording_id, activate_item_list);
    }
    bool SetEntryFollowUpState(const std::string& recording_id, bool follow_up,
                               bool follow_up_completed);
    bool SetEntryChecked(const std::string& recording_id, bool checked);

    epaper_ui::TodosPageState BuildState() const;

    const std::vector<DueAlarm>& due_alarms() const { return due_alarms_; }
    bool has_due_card() const { return view_mode_ == TodosPageViewMode::kActive && !due_alarms_.empty(); }
    bool due_card_focused() const
    {
        return IsRoleFocused(page_navigation::NavigationItemRole::kTodosPageDueCard);
    }
    // The entry behind the due card (the most recent due alarm), or nullptr.
    const TimelineEntry* DueCardEntry() const;

    int TimelineGroupCount() const { return focus_.GroupCount(); }
    int FocusedTimelineGroupIndex() const { return focus_.FocusedGroupIndex(); }
    const TimelineEntry* SelectedEntry() const { return focus_.SelectedEntry(); }
    bool HasOnlyEmptyGroup() const { return focus_.HasOnlyEmptyGroup(); }
    bool item_list_active() const { return focus_.ItemListActive(); }
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const
    {
        return focus_.IsRoleFocused(role);
    }

    const page_navigation::NavigationModel& navigation_model() const
    {
        return focus_.navigation_model();
    }
    const page_navigation::RovingFocus& focus() const { return focus_.focus(); }

private:
    std::vector<TimelineGroup> BuildGroups() const;
    std::vector<DueAlarm> BuildDueAlarms() const;
    void Rebuild(bool preserve_selection);

    TimelineGroupFocus<TimelineEntry> focus_;
    std::vector<recording_archive_service::RecordingEntry> recordings_ = {};
    std::vector<DueAlarm> due_alarms_ = {};
    TodosClock clock_ = {};
    TodosPageViewMode view_mode_ = TodosPageViewMode::kActive;
};

#endif  // TODOS_PAGE_COORDINATOR_H_
