#include "shopping_page_coordinator.h"
#include "feature_flags.h"

#include <algorithm>
#include <cctype>
#include <ctime>

#include "project_assets.h"
#include "timeline_format.h"
#include "topic_service.h"

namespace {

using recording_archive_service::RecordingEntry;
using recording_archive_service::RecordingTag;

constexpr const char* kUncategorized = "Other";

int64_t EntryUnixSeconds(const RecordingEntry& entry)
{
    if (entry.metadata.created_unix_seconds > 0) {
        return entry.metadata.created_unix_seconds;
    }
    return entry.modified_unix_seconds;
}

// The AI's category is the item's first topic (Shopping topics); none -> "Other".
std::string CategoryName(const std::vector<std::string>& topic_ids,
                         const topic_service::Snapshot& topics)
{
    for (const std::string& id : topic_ids) {
        for (const topic_service::Topic& topic : topics.topics) {
            if (topic.id == id) {
                return topic.name;
            }
        }
    }
    return kUncategorized;
}

}  // namespace

ShoppingPageCoordinator::ShoppingPageCoordinator()
    : focus_(page_navigation::NavigationItemSection::kShoppingPageTimelineGroups,
             page_navigation::NavigationItemRole::kShoppingPageTimelineGroup)
{
    focus_.Show({}, page_navigation::BuildShoppingPageNavigationModel(0));
}

bool ShoppingPageCoordinator::IsExpired(const RecordingEntry& entry, int64_t now_unix_seconds)
{
    return entry.metadata.tag == RecordingTag::kShopping && entry.metadata.completed &&
           entry.metadata.completed_unix_seconds > 0 && now_unix_seconds > 0 &&
           now_unix_seconds - entry.metadata.completed_unix_seconds >= kTickedKeepSeconds;
}

std::vector<ShoppingPageCoordinator::TimelineGroup> ShoppingPageCoordinator::BuildGroups(
    const std::vector<RecordingEntry>& recordings) const
{
    std::vector<TimelineGroup> groups;
    const topic_service::Snapshot topics = topic_service::GetSnapshot();
    const int64_t now = static_cast<int64_t>(std::time(nullptr));

    std::vector<const RecordingEntry*> sorted;
    for (const RecordingEntry& entry : recordings) {
        if (entry.metadata.tag == RecordingTag::kShopping && !IsExpired(entry, now)) {
            sorted.push_back(&entry);
        }
    }
    // Open items first, newest first within each half; ticked ones sink to the bottom (grey).
    std::sort(sorted.begin(), sorted.end(), [](const RecordingEntry* a, const RecordingEntry* b) {
        if (a->metadata.completed != b->metadata.completed) {
            return !a->metadata.completed;
        }
        return EntryUnixSeconds(*a) > EntryUnixSeconds(*b);
    });

    // Gemini only: no categories (the AI sorts them on a server), one plain list, no header.
    const bool categorized = feature_flags::ServerConnected();
    for (const RecordingEntry* entry_ptr : sorted) {
        const RecordingEntry& entry = *entry_ptr;
        const std::string category =
            categorized ? CategoryName(entry.metadata.topic_ids, topics) : std::string("all");
        int group_index = -1;
        for (size_t index = 0; index < groups.size(); ++index) {
            if (groups[index].date_key == category) {
                group_index = static_cast<int>(index);
                break;
            }
        }
        if (group_index < 0) {
            // Section headers are caps in the design.
            std::string label = categorized ? category : std::string();
            std::transform(label.begin(), label.end(), label.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            groups.push_back({category, label, {}});
            group_index = static_cast<int>(groups.size()) - 1;
        }

        const std::string text = timeline_format::TrimTranscript(entry.transcript_text);
        const bool has_text = entry.metadata.has_transcript && !text.empty();

        TimelineEntry item = {};
        item.recording_id = entry.recording_id;
        item.recording_path = entry.recording_path;
        item.has_audio_file = entry.has_audio_file;
        item.completed = entry.metadata.completed;
        item.item.header.time_text = timeline_format::FormatTimeLabel(
            entry.metadata.time_valid, entry.metadata.created_unix_seconds);
        item.item.body_text = has_text ? text : "Transcribing...";
        item.item.accessory.kind = epaper_ui::ListItemAccessoryKind::kCheckbox;
        item.item.accessory.checked = entry.metadata.completed;
        groups[static_cast<size_t>(group_index)].entries.push_back(std::move(item));
    }

    if (groups.empty()) {
        groups.push_back({"all", categorized ? "ALL" : "", {}});
    }
    return groups;
}

void ShoppingPageCoordinator::Show(const std::vector<RecordingEntry>& recordings)
{
    std::vector<TimelineGroup> groups = BuildGroups(recordings);
    const int group_count = static_cast<int>(groups.size());
    focus_.Show(std::move(groups), page_navigation::BuildShoppingPageNavigationModel(group_count));
}

void ShoppingPageCoordinator::RefreshFromArchive(const std::vector<RecordingEntry>& recordings)
{
    std::vector<TimelineGroup> groups = BuildGroups(recordings);
    const int group_count = static_cast<int>(groups.size());
    focus_.RefreshPreservingSelection(std::move(groups),
                                      page_navigation::BuildShoppingPageNavigationModel(group_count));
}

bool ShoppingPageCoordinator::SetEntryChecked(const std::string& recording_id, bool checked)
{
    TimelineEntry* entry = focus_.MutableEntry(recording_id);
    if (entry == nullptr) {
        return false;
    }
    entry->completed = checked;
    entry->item.accessory.checked = checked;
    return true;
}

epaper_ui::NotesPageState ShoppingPageCoordinator::BuildState() const
{
    epaper_ui::NotesPageState state = {};
    state.title_text = "Shopping";
    state.navigation_focus_index = focus_.focus().index();

    epaper_ui::TimelineListState timeline = {};
    timeline.item_label_plural = "Items";
    timeline.variant = epaper_ui::TimelineVariant::kShopping;
    timeline.empty_state_text = "Nothing to buy";
    timeline.empty_state_icon_asset = project_assets::GetIcon(EmbeddedIconId::kCheck);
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
