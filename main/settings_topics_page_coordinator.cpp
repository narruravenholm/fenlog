#include "settings_topics_page_coordinator.h"

#include "feature_flags.h"
#include "recording_session_service.h"

namespace {

using page_navigation::NavigationItemRole;
using topic_service::Section;

constexpr const char* kHubNoteGeminiOnly =
    "Open a list and hold the mic to add one.\n"
    "Give entries a topic yourself: open the\n"
    "entry, then Edit topics.";
constexpr const char* kHubNoteServer =
    "The AI picks from these lists. New ones\n"
    "show a sparkle until you keep or remove them.\n"
    "Also reachable via the tag icon in a section.";

const char* SectionTitle(int section)
{
    switch (static_cast<Section>(section)) {
        case Section::kTodos:
            return "Todo topics";
        case Section::kShopping:
            return "Shopping topics";
        default:
            return "Notes topics";
    }
}

std::string CountText(int count, int section)
{
    const char* one = section == static_cast<int>(Section::kShopping) ? "item"
                      : section == static_cast<int>(Section::kTodos)  ? "todo"
                                                                       : "note";
    return std::to_string(count) + " " + one + (count == 1 ? "" : "s");
}

}  // namespace

SettingsTopicsPageCoordinator::SettingsTopicsPageCoordinator() = default;

void SettingsTopicsPageCoordinator::RebuildNavigationModel(int row_count)
{
    navigation_model_ = page_navigation::BuildSettingsTopicsPageNavigationModel(row_count);
}

void SettingsTopicsPageCoordinator::Show(int row_count)
{
    RebuildNavigationModel(row_count);
    focus_.Configure(navigation_model_.item_count, 0);
}

void SettingsTopicsPageCoordinator::Sync(int row_count)
{
    const int previous_index = focus_.index();
    RebuildNavigationModel(row_count);
    focus_.Configure(navigation_model_.item_count, previous_index);
}

bool SettingsTopicsPageCoordinator::MoveFocus(int delta)
{
    return focus_.Move(delta);
}

bool SettingsTopicsPageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool SettingsTopicsPageCoordinator::IsRoleFocused(NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

int SettingsTopicsPageCoordinator::FocusedTopicIndex() const
{
    const page_navigation::NavigationItemDescriptor* item = navigation_model_.ItemAt(focus_.index());
    if (item == nullptr || item->role != NavigationItemRole::kSettingsTopicsTopicRow) {
        return -1;
    }
    return item->item_index;
}

std::vector<topic_service::Topic> SettingsTopicsPageCoordinator::SectionTopics(
    const topic_service::Snapshot& snapshot) const
{
    std::vector<topic_service::Topic> used;
    std::vector<topic_service::Topic> suggested;
    for (const topic_service::Topic& topic : snapshot.topics) {
        if (static_cast<int>(topic.section) != section_) {
            continue;
        }
        (topic.suggested ? suggested : used).push_back(topic);
    }
    used.insert(used.end(), suggested.begin(), suggested.end());
    return used;
}

bool SettingsTopicsPageCoordinator::HasFailedVoiceTopic() const
{
    topic_service::Section job_section = topic_service::Section::kNotes;
    return section_ != kHub &&
           recording_session_service::TopicCaptureState(&job_section) ==
               recording_session_service::TopicActionState::kFailed &&
           static_cast<int>(job_section) == section_;
}

int SettingsTopicsPageCoordinator::RowCount(const topic_service::Snapshot& snapshot) const
{
    if (section_ == kHub) {
        return kHubRowCount;
    }
    // A failed voice topic adds one focusable "Retry" row after the topics.
    return static_cast<int>(SectionTopics(snapshot).size()) + (HasFailedVoiceTopic() ? 1 : 0);
}

epaper_ui::SettingsTopicsPageState SettingsTopicsPageCoordinator::BuildState(
    const topic_service::Snapshot& snapshot) const
{
    epaper_ui::SettingsTopicsPageState state = {};
    state.navigation_focus_index = focus_.index();
    const int focused = FocusedTopicIndex();

    if (section_ == kHub) {
        state.hub = true;
        state.title_text = "Topics";
        state.note_text = feature_flags::ServerConnected() ? kHubNoteServer : kHubNoteGeminiOnly;
        epaper_ui::SettingsCardSection card = {.title = "Per section"};
        const char* names[kHubRowCount] = {"Notes tags", "Todo topics", "Shopping categories"};
        for (int s = 0; s < kHubRowCount; ++s) {
            int used = 0;
            int fresh = 0;
            for (const topic_service::Topic& topic : snapshot.topics) {
                if (static_cast<int>(topic.section) != s) {
                    continue;
                }
                ++(topic.suggested ? fresh : used);
            }
            std::string value = std::to_string(used);
            if (fresh > 0) {
                value += " \xC2\xB7 " + std::to_string(fresh) + " new";
            }
            card.rows.push_back({.label = names[s],
                                 .value = value,
                                 .accessory = epaper_ui::SettingsCardAccessory::kChevron});
        }
        card.rows.push_back({.label = "Follow up", .value = "Notes tags + Todo topics"});
        state.list.sections.push_back(std::move(card));
        state.list.selected_index = focused;
        return state;
    }

    state.hub = false;
    state.title_text = SectionTitle(section_);
    epaper_ui::SettingsCardSection card = {.title = "Used by the AI"};
    const std::vector<topic_service::Topic> topics = SectionTopics(snapshot);
    int used_count = 0;
    for (size_t i = 0; i < topics.size(); ++i) {
        const topic_service::Topic& topic = topics[i];
        const auto it = entry_counts_.find(topic.id);
        const int count = it != entry_counts_.end() ? it->second : 0;
        if (topic.suggested) {
            state.suggested.push_back({topic.name, CountText(count, section_)});
            continue;
        }
        ++used_count;
        epaper_ui::SettingsCardRow row = {.label = topic.name};
        if (topic.pending_delete_since > 0) {
            row.value = "pending delete";
            row.disabled = true;
            row.strike = true;
        } else {
            row.value = CountText(count, section_);
        }
        card.rows.push_back(std::move(row));
    }
    // A voice-added topic of this section: "Transcribing..." while it runs (not focusable), or a
    // "Retry" row (focusable, last) when the name could not be caught.
    topic_service::Section job_section = topic_service::Section::kNotes;
    const recording_session_service::TopicActionState job =
        recording_session_service::TopicCaptureState(&job_section);
    if (static_cast<int>(job_section) == section_) {
        if (job == recording_session_service::TopicActionState::kInProgress) {
            state.suggested.push_back({"Transcribing...", "new topic", true});
        } else if (job == recording_session_service::TopicActionState::kFailed) {
            state.suggested.push_back({"Couldn't catch a name", "Retry", true});
        }
    }
    // Gemini mode: shopping has no categories (they need a server), so the list is greyed.
    if (section_ == static_cast<int>(topic_service::Section::kShopping) &&
        !feature_flags::ServerConnected()) {
        for (epaper_ui::SettingsCardRow& row : card.rows) {
            row.disabled = true;
        }
        state.hint_text = "Shopping categories need a Fenlog server.";
    }
    state.list.sections.push_back(std::move(card));
    if (focused >= 0 && focused < used_count) {
        state.list.selected_index = focused;
    } else if (focused >= used_count) {
        state.selected_suggested = focused - used_count;
    }
    return state;
}
