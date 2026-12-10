#include "wifi_page_interactions.h"

#include "shared_page_interactions.h"

namespace wifi_page_interactions {

ActivateResult HandlePrimaryActivate(WifiPageCoordinator& coordinator)
{
    const NetworkRow row = coordinator.FocusedRow();
    if (row != NetworkRow::kNone) {
        return {
            .intent = ActivateIntent::kActivateRow,
            .handled = true,
            .play_activate_cue = true,
            .row = row,
        };
    }
    return shared_page_interactions::HandleFooterPrimaryActivate<ActivateResult>(
        coordinator,
        ActivateIntent::kShowHome,
        ActivateIntent::kShowSettings,
        ActivateIntent::kForceRefresh,
        ActivateIntent::kShowTime);
}

void ApplyPrimaryActivateResult(const ActivateResult& result, const ActivateCallbacks& callbacks)
{
    if (!result.handled) {
        return;
    }
    const auto call = [](const std::function<void()>& fn) {
        if (fn) {
            fn();
        }
    };
    switch (result.intent) {
        case ActivateIntent::kShowHome:
            call(callbacks.show_home);
            return;
        case ActivateIntent::kShowSettings:
            call(callbacks.show_settings);
            return;
        case ActivateIntent::kShowTime:
            call(callbacks.show_time);
            return;
        case ActivateIntent::kForceRefresh:
            call(callbacks.force_refresh);
            return;
        case ActivateIntent::kActivateRow:
            if (callbacks.activate_row) {
                callbacks.activate_row(result.row);
            }
            return;
        case ActivateIntent::kNone:
        default:
            return;
    }
}

FocusMoveResult HandleMoveFocus(WifiPageCoordinator& coordinator, int delta)
{
    if (!coordinator.MoveFocus(delta)) {
        return {};
    }
    page_actions::FocusMoveOutcome outcome = {};
    outcome.handled = true;
    outcome.play_navigation_cue = true;
    outcome.apply_page_state = true;
    return outcome;
}

}  // namespace wifi_page_interactions
