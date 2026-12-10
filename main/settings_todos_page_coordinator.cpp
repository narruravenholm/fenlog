#include "settings_todos_page_coordinator.h"

#include <string>

using epaper_ui::SettingsCardAccessory;
using epaper_ui::SettingsCardRow;
using epaper_ui::SettingsCardSection;

std::string FeaturesDaysText(int days, bool after)
{
    if (days <= 0) {
        return after ? "never" : "forever";
    }
    const std::string n = std::to_string(days) + (days == 1 ? " day" : " days");
    return after ? "after " + n : n;
}

namespace {

SettingsCardRow Toggle(const char* label, bool on, bool disabled = false)
{
    SettingsCardRow row = {};
    row.label = label;
    row.accessory = SettingsCardAccessory::kToggle;
    row.toggle_on = on;
    row.disabled = disabled;
    return row;
}

}  // namespace

SettingsTodosPageCoordinator::SettingsTodosPageCoordinator() = default;

void SettingsTodosPageCoordinator::Show()
{
    focus_.Configure(navigation_model_.item_count, 0);
}

bool SettingsTodosPageCoordinator::MoveFocus(int delta)
{
    return focus_.Move(delta);
}

bool SettingsTodosPageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool SettingsTodosPageCoordinator::IsRoleFocused(page_navigation::NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

FeaturesRow SettingsTodosPageCoordinator::FocusedRow() const
{
    const page_navigation::NavigationItemDescriptor* item = navigation_model_.ItemAt(focus_.index());
    if (item == nullptr || item->role != page_navigation::NavigationItemRole::kSettingsTodosRow) {
        return FeaturesRow::kCount;
    }
    return static_cast<FeaturesRow>(item->item_index);
}

epaper_ui::SettingsTodosPageState SettingsTodosPageCoordinator::BuildState(
    const FeaturesValues& values) const
{
    const feature_flags::Flags& f = values.flags;
    epaper_ui::SettingsTodosPageState state = {};
    state.navigation_focus_index = focus_.index();
    state.list.section_gap = 20;
    state.list.compact_toggles = true;
    state.list.scrollbar = true;
    const FeaturesRow focused = FocusedRow();
    state.list.selected_index = focused == FeaturesRow::kCount ? -1 : static_cast<int>(focused);

    SettingsCardSection capture = {.title = "Capture"};
    capture.rows.push_back({.label = "Notes", .value = "always on"});
    capture.rows.push_back(Toggle("Todos", f.todos));
    capture.rows.push_back(Toggle("Reminders", f.todo_alarms && f.todos, !f.todos));
    capture.rows.push_back(Toggle("Shopping", f.shopping));
    capture.rows.push_back(Toggle("Follow up", f.follow_up));
    capture.note = "Switched-off sections disappear from Home.";
    state.list.sections.push_back(std::move(capture));

    // Articles come from a Fenlog server, which this firmware does not have: shown off and grey.
    SettingsCardSection reading = {.title = "Reading"};
    reading.rows.push_back(Toggle("Articles", false, true));
    reading.rows.push_back(Toggle("Books", f.books));
    reading.note = "Both on: Reading shows Articles | Books tabs.\nOne on: it opens that list directly.";
    state.list.sections.push_back(std::move(reading));

    // The AI sorts into topics and suggests tags only with a server: grey and off without one.
    const bool server = feature_flags::ServerConnected();
    SettingsCardSection ai = {.title = "AI"};
    ai.rows.push_back(Toggle("Auto topics + tags", server && f.auto_topics, !server));
    ai.rows.push_back(Toggle("Suggest new tags", server && f.suggest_tags && f.auto_topics,
                             !server || !f.auto_topics));
    if (!server) {
        ai.note = "Needs a server. With the Gemini key\nyou pick topics yourself.";
    }
    state.list.sections.push_back(std::move(ai));

    SettingsCardSection archive = {.title = "Archive"};
    archive.rows.push_back({.label = "Move done todos to Archive",
                            .value = FeaturesDaysText(values.archive_after_days, true)});
    archive.rows.push_back({.label = "Delete from Archive",
                            .value = FeaturesDaysText(values.archive_keep_days, true)});
    archive.note = "Done todos stay in the list, then move to\nTodos > Archive, then are deleted.";
    state.list.sections.push_back(std::move(archive));
    return state;
}
