#include "todos_page_interactions.h"

#include "shared_page_interactions.h"

namespace todos_page_interactions {
namespace {

using page_navigation::NavigationItemRole;

}  // namespace

ActivateResult HandlePrimaryActivate(TodosPageCoordinator& coordinator)
{
    ActivateResult result = {};

    const auto simple = [&result](ActivateIntent intent) {
        result.handled = true;
        result.play_activate_cue = true;
        result.intent = intent;
        return result;
    };
    if (coordinator.IsRoleFocused(NavigationItemRole::kTodosPageDueCard)) {
        return simple(ActivateIntent::kOpenDueAlarm);
    }
    if (coordinator.IsRoleFocused(NavigationItemRole::kFooterArchive)) {
        return simple(ActivateIntent::kToggleArchive);
    }
    if (coordinator.IsRoleFocused(NavigationItemRole::kFooterInfo)) {
        return simple(ActivateIntent::kShowInfo);
    }

    if (coordinator.IsRoleFocused(NavigationItemRole::kTodosPageTimelineGroup)) {
        result.handled = true;
        if (coordinator.item_list_active()) {
            // A todo is selected -> open its actions modal.
            result.intent = ActivateIntent::kOpenItemActions;
            result.play_activate_cue = true;
        } else if (coordinator.EnterFocusedGroup()) {
            // Entered the group's item list; repaint to show the active state.
            result.play_activate_cue = true;
            result.apply_page_state = true;
        }
        return result;
    }

    return shared_page_interactions::HandleFooterPrimaryActivate<ActivateResult>(
        coordinator, ActivateIntent::kShowHome, ActivateIntent::kShowSettings,
        ActivateIntent::kShowWifi, ActivateIntent::kShowTime);
}

void ApplyPrimaryActivateResult(const ActivateResult& result, const ActivateCallbacks& callbacks)
{
    switch (result.intent) {
        case ActivateIntent::kShowHome:
            if (callbacks.show_home) {
                callbacks.show_home();
            }
            break;
        case ActivateIntent::kShowSettings:
            if (callbacks.show_settings) {
                callbacks.show_settings();
            }
            break;
        case ActivateIntent::kShowWifi:
            if (callbacks.show_wifi) {
                callbacks.show_wifi();
            }
            break;
        case ActivateIntent::kShowTime:
            if (callbacks.show_time) {
                callbacks.show_time();
            }
            break;
        case ActivateIntent::kOpenItemActions:
            if (callbacks.open_item_actions) {
                callbacks.open_item_actions();
            }
            break;
        case ActivateIntent::kToggleArchive:
            if (callbacks.toggle_archive) {
                callbacks.toggle_archive();
            }
            break;
        case ActivateIntent::kShowInfo:
            if (callbacks.show_info) {
                callbacks.show_info();
            }
            break;
        case ActivateIntent::kOpenDueAlarm:
            if (callbacks.open_due_alarm) {
                callbacks.open_due_alarm();
            }
            break;
        case ActivateIntent::kNone:
        default:
            break;
    }
}

FocusMoveResult HandleMoveFocus(TodosPageCoordinator& coordinator, int delta)
{
    FocusMoveResult result = {};
    if (!coordinator.MoveFocus(delta)) {
        return result;
    }
    result.handled = true;
    result.play_navigation_cue = true;
    result.apply_page_state = true;
    result.sync_footer_projection = true;
    return result;
}

}  // namespace todos_page_interactions
