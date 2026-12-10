#include "todos_page_coordinator.h"

#include <algorithm>
#include <ctime>

#include "drawn_icons.h"
#include "project_assets.h"
#include "timeline_format.h"
#include "timezone_service.h"
#include "todo_schedule.h"

namespace {

using recording_archive_service::RecordingEntry;
using recording_archive_service::RecordingTag;

constexpr const char* kUnsortedKey = "~unsorted";  // sorts after every date key
constexpr const char* kArchiveKey = "archive";

int64_t EntryUnixSeconds(const RecordingEntry& entry)
{
    if (entry.metadata.created_unix_seconds > 0) {
        return entry.metadata.created_unix_seconds;
    }
    return entry.modified_unix_seconds;
}

const EmbeddedImageAsset* PinIcon()
{
    return project_assets::GetIcon(EmbeddedIconId::kPin);
}

std::string TitleOf(const RecordingEntry& entry)
{
    const std::string transcript = timeline_format::TrimTranscript(entry.transcript_text);
    if (entry.metadata.has_transcript && !transcript.empty()) {
        return transcript;
    }
    return "Transcribing...";
}

// The day a todo shows under: its planned day, or Today for an open todo planned in the past
// (it carries over until done), or Unsorted when it has no day.
std::string GroupKey(const RecordingEntry& entry, const TodosClock& clock)
{
    const std::string& planned = entry.metadata.planned_date;
    if (planned.empty()) {
        return kUnsortedKey;
    }
    if (!clock.today.empty() && planned < clock.today && !entry.metadata.completed) {
        return clock.today;
    }
    return planned;
}

std::string GroupLabel(const std::string& key, const TodosClock& clock)
{
    if (key == kUnsortedKey) {
        return "Unsorted";
    }
    if (key == kArchiveKey) {
        return "Archive";
    }
    todo_schedule::Date today = {};
    todo_schedule::Date day = {};
    if (todo_schedule::ParseIsoDate(clock.today, &today) &&
        todo_schedule::ParseIsoDate(key, &day)) {
        const int delta = todo_schedule::DaysBetween(today, day);
        if (delta == 0) {
            return "Today";
        }
        if (delta == 1) {
            return "Tomorrow";
        }
        if (delta == -1) {
            return "Yesterday";
        }
    }
    return timeline_format::FormatDateLabel(key);
}

bool AlarmIsDue(const RecordingEntry& entry, const TodosClock& clock)
{
    const auto& m = entry.metadata;
    if (m.tag != RecordingTag::kTask || m.archived || m.completed || !m.alarm_enabled ||
        m.alarm_minutes < 0 || m.alarm_dismissed_unix_seconds > 0 || m.planned_date.empty() ||
        clock.today.empty()) {
        return false;
    }
    if (m.planned_date < clock.today) {
        return true;
    }
    return m.planned_date == clock.today && m.alarm_minutes <= clock.minutes_now;
}

std::string DeletesInText(const RecordingEntry& entry, const TodosClock& clock)
{
    const int keep_days = recording_archive_service::GetArchiveKeepDays();
    if (keep_days <= 0 || entry.metadata.archived_unix_seconds <= 0 || clock.unix_now <= 0) {
        return {};
    }
    const int64_t age_days = (clock.unix_now - entry.metadata.archived_unix_seconds) / 86400;
    const int64_t left = std::max<int64_t>(0, keep_days - age_days);
    if (left <= 1) {
        return "deletes tomorrow";
    }
    return "deletes in " + std::to_string(left) + " days";
}

}  // namespace

TodosClock ReadTodosClock()
{
    TodosClock clock = {};
    clock.today = timezone_service::GetSnapshot().runtime.current_date;
    const std::time_t now = std::time(nullptr);
    clock.unix_now = static_cast<int64_t>(now);
    std::tm local = {};
    localtime_r(&now, &local);
    clock.minutes_now = (local.tm_hour * 60) + local.tm_min;
    return clock;
}

TodosPageCoordinator::TodosPageCoordinator()
    : focus_(page_navigation::NavigationItemSection::kTodosPageTimelineGroups,
             page_navigation::NavigationItemRole::kTodosPageTimelineGroup)
{
    focus_.Show({}, page_navigation::BuildTodosPageNavigationModel(0, false));
}

std::vector<TodosPageCoordinator::TimelineGroup> TodosPageCoordinator::BuildGroups() const
{
    const bool archive_view = view_mode_ == TodosPageViewMode::kArchived;

    std::vector<const RecordingEntry*> todos;
    todos.reserve(recordings_.size());
    for (const RecordingEntry& entry : recordings_) {
        if (entry.metadata.tag == RecordingTag::kTask && entry.metadata.archived == archive_view) {
            todos.push_back(&entry);
        }
    }

    std::vector<std::pair<std::string, const RecordingEntry*>> keyed;
    keyed.reserve(todos.size());
    for (const RecordingEntry* entry : todos) {
        keyed.emplace_back(archive_view ? std::string(kArchiveKey) : GroupKey(*entry, clock_), entry);
    }
    // Day order, then inside a day: open before done, alarms by time, then oldest first.
    std::sort(keyed.begin(), keyed.end(), [&](const auto& a, const auto& b) {
        if (a.first != b.first) {
            return a.first < b.first;
        }
        const auto& ma = a.second->metadata;
        const auto& mb = b.second->metadata;
        if (archive_view) {
            return ma.archived_unix_seconds > mb.archived_unix_seconds;
        }
        if (ma.completed != mb.completed) {
            return !ma.completed;
        }
        const int ta = ma.alarm_minutes >= 0 ? ma.alarm_minutes : 24 * 60;
        const int tb = mb.alarm_minutes >= 0 ? mb.alarm_minutes : 24 * 60;
        if (ta != tb) {
            return ta < tb;
        }
        return EntryUnixSeconds(*a.second) < EntryUnixSeconds(*b.second);
    });

    std::vector<TimelineGroup> groups;
    for (const auto& [key, entry_ptr] : keyed) {
        const RecordingEntry& entry = *entry_ptr;
        if (groups.empty() || groups.back().date_key != key) {
            groups.push_back({key, GroupLabel(key, clock_), {}});
        }

        TimelineEntry timeline_entry = {};
        timeline_entry.recording_id = entry.recording_id;
        timeline_entry.recording_path = entry.recording_path;
        timeline_entry.title = TitleOf(entry);
        timeline_entry.planned_date = entry.metadata.planned_date;
        timeline_entry.has_audio_file = entry.has_audio_file;
        timeline_entry.follow_up = entry.metadata.follow_up;
        timeline_entry.follow_up_completed = entry.metadata.follow_up_completed;
        timeline_entry.completed = entry.metadata.completed;
        timeline_entry.archived = entry.metadata.archived;
        timeline_entry.alarm_minutes = entry.metadata.alarm_minutes;
        timeline_entry.alarm_enabled = entry.metadata.alarm_enabled;
        timeline_entry.alarm_loud = entry.metadata.alarm_loud;
        timeline_entry.topic_ids = entry.metadata.topic_ids;

        epaper_ui::ListItemState& item = timeline_entry.item;
        const bool shows_alarm = !archive_view && entry.metadata.alarm_enabled &&
                                 entry.metadata.alarm_minutes >= 0;
        item.header.icon_asset = shows_alarm ? drawn_icons::Get(DrawnIconId::kBell) : nullptr;
        item.header.tag_icon_asset = entry.metadata.follow_up ? PinIcon() : nullptr;
        item.header.time_text =
            archive_view ? DeletesInText(entry, clock_)
                         : (entry.metadata.alarm_minutes >= 0
                                ? todo_schedule::FormatTime(entry.metadata.alarm_minutes, true)
                                : std::string{});
        item.body_text = timeline_entry.title;
        item.accessory.kind = epaper_ui::ListItemAccessoryKind::kCheckbox;
        item.accessory.checked = entry.metadata.completed;
        groups.back().entries.push_back(std::move(timeline_entry));
    }

    if (groups.empty()) {
        groups.push_back({archive_view ? kArchiveKey : "today",
                          archive_view ? "Archive" : "Today", {}});
    }
    return groups;
}

std::vector<TodosPageCoordinator::DueAlarm> TodosPageCoordinator::BuildDueAlarms() const
{
    std::vector<DueAlarm> due;
    for (const RecordingEntry& entry : recordings_) {
        if (AlarmIsDue(entry, clock_)) {
            due.push_back({entry.recording_id, TitleOf(entry), entry.metadata.alarm_minutes,
                           entry.metadata.alarm_loud});
        }
    }
    // Most recent alarm first: that's the one the card names.
    std::sort(due.begin(), due.end(),
              [](const DueAlarm& a, const DueAlarm& b) { return a.alarm_minutes > b.alarm_minutes; });
    return due;
}

void TodosPageCoordinator::Rebuild(bool preserve_selection)
{
    due_alarms_ = BuildDueAlarms();
    std::vector<TimelineGroup> groups = BuildGroups();
    const int group_count = static_cast<int>(groups.size());
    page_navigation::NavigationModel model =
        page_navigation::BuildTodosPageNavigationModel(group_count, has_due_card());
    if (preserve_selection) {
        focus_.RefreshPreservingSelection(std::move(groups), model);
    } else {
        focus_.Show(std::move(groups), model);
    }
}

void TodosPageCoordinator::Show(const std::vector<RecordingEntry>& recordings,
                                const TodosClock& clock)
{
    recordings_ = recordings;
    clock_ = clock;
    // Every fresh entry starts on the timeline, not the archive.
    view_mode_ = TodosPageViewMode::kActive;
    Rebuild(false);
}

void TodosPageCoordinator::RefreshFromArchive(const std::vector<RecordingEntry>& recordings,
                                              const TodosClock& clock)
{
    recordings_ = recordings;
    clock_ = clock;
    Rebuild(true);
}

void TodosPageCoordinator::ToggleArchiveView()
{
    view_mode_ = view_mode_ == TodosPageViewMode::kActive ? TodosPageViewMode::kArchived
                                                          : TodosPageViewMode::kActive;
    Rebuild(false);
    // Keep focus on the Archive button so a second press switches straight back.
    const int archive_index =
        focus_.navigation_model().IndexOfRole(page_navigation::NavigationItemRole::kFooterArchive);
    if (archive_index >= 0) {
        (void)focus_.SetFocusIndex(archive_index);
    }
}

const TodosPageCoordinator::TimelineEntry* TodosPageCoordinator::DueCardEntry() const
{
    if (due_alarms_.empty()) {
        return nullptr;
    }
    for (const TimelineGroup& group : focus_.groups()) {
        for (const TimelineEntry& entry : group.entries) {
            if (entry.recording_id == due_alarms_.front().recording_id) {
                return &entry;
            }
        }
    }
    return nullptr;
}

bool TodosPageCoordinator::SetEntryFollowUpState(const std::string& recording_id, bool follow_up,
                                                 bool follow_up_completed)
{
    TimelineEntry* entry = focus_.MutableEntry(recording_id);
    if (entry == nullptr) {
        return false;
    }
    entry->follow_up = follow_up;
    entry->follow_up_completed = follow_up_completed;
    entry->item.header.tag_icon_asset = follow_up ? PinIcon() : nullptr;
    return true;
}

bool TodosPageCoordinator::SetEntryChecked(const std::string& recording_id, bool checked)
{
    TimelineEntry* entry = focus_.MutableEntry(recording_id);
    if (entry == nullptr) {
        return false;
    }
    entry->completed = checked;
    entry->item.accessory.checked = checked;
    return true;
}

epaper_ui::TodosPageState TodosPageCoordinator::BuildState() const
{
    const bool archive_view = view_mode_ == TodosPageViewMode::kArchived;

    epaper_ui::TodosPageState state = {};
    state.title_text = archive_view ? "Archive" : "Todos";
    state.navigation_focus_index = focus_.focus().index();

    if (has_due_card()) {
        const DueAlarm& latest = due_alarms_.front();
        state.due_card.visible = true;
        state.due_card.focused = due_card_focused();
        if (due_alarms_.size() == 1) {
            state.due_card.title_text = latest.title;
            std::string detail = "due " + todo_schedule::FormatTime(latest.alarm_minutes, true);
            const int ago = clock_.minutes_now - latest.alarm_minutes;
            if (ago > 0 && ago < 24 * 60) {
                detail += ago < 60 ? " · " + std::to_string(ago) + " min ago"
                                   : " · " + std::to_string(ago / 60) + " h ago";
            }
            state.due_card.detail_text = detail;
        } else {
            const int earliest = due_alarms_.back().alarm_minutes;
            state.due_card.title_text = std::to_string(due_alarms_.size()) + " alarms due";
            state.due_card.detail_text =
                "since " + todo_schedule::FormatTime(earliest, true) + " · open for the first";
        }
    }

    epaper_ui::TimelineListState timeline = {};
    timeline.item_label_plural = "Todos";
    timeline.variant = archive_view ? epaper_ui::TimelineVariant::kArchive
                                    : epaper_ui::TimelineVariant::kTodos;
    timeline.empty_state_text = archive_view ? "Nothing archived" : "No todos available";
    timeline.empty_state_icon_asset = project_assets::GetIcon(EmbeddedIconId::kTaskStart);
    timeline.visible_group_index = focus_.VisibleGroupIndex();
    timeline.focused_group_index = focus_.FocusedGroupIndex();
    timeline.active_group_index = focus_.ItemListActive() ? focus_.ActiveGroupIndex() : -1;
    timeline.selected_item_index = focus_.ItemListActive() ? focus_.ItemFocusIndex() : -1;
    timeline.groups.reserve(focus_.groups().size());
    for (const TimelineGroup& group : focus_.groups()) {
        epaper_ui::TimelineGroupState group_state = {};
        group_state.label_text = group.label_text;
        group_state.items.reserve(group.entries.size());
        for (const TimelineEntry& entry : group.entries) {
            group_state.items.push_back(entry.item);
        }
        timeline.groups.push_back(std::move(group_state));
    }
    state.timeline = std::move(timeline);
    return state;
}
