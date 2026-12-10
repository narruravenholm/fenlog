#include "settings_todos_page_interactions.h"

namespace settings_todos_page_interactions {
namespace {

using page_navigation::NavigationItemRole;

}  // namespace

ActivateResult HandlePrimaryActivate(const SettingsTodosPageCoordinator& coordinator)
{
    ActivateResult result = {};

    if (coordinator.FocusedRow() != FeaturesRow::kCount) {
        result.handled = true;
        result.play_activate_cue = true;
        result.intent = ActivateIntent::kActivateRow;
        result.row = coordinator.FocusedRow();
        return result;
    }
    if (coordinator.IsRoleFocused(NavigationItemRole::kFooterHome)) {
        result.handled = true;
        result.play_activate_cue = true;
        result.intent = ActivateIntent::kShowHome;
        return result;
    }

    return result;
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
        case ActivateIntent::kShowArchiveAfterModal:
            if (callbacks.show_archive_after_modal) {
                callbacks.show_archive_after_modal();
            }
            break;
        case ActivateIntent::kActivateRow:
            if (callbacks.activate_row) {
                callbacks.activate_row(result.row);
            }
            break;
        case ActivateIntent::kNone:
        default:
            break;
    }
}

FocusMoveResult HandleMoveFocus(SettingsTodosPageCoordinator& coordinator, int delta)
{
    FocusMoveResult result = {};
    if (!coordinator.MoveFocus(delta)) {
        return result;
    }
    result.handled = true;
    result.play_navigation_cue = true;
    result.apply_page_state = true;
    return result;
}

}  // namespace settings_todos_page_interactions
