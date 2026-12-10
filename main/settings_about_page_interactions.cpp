#include "settings_about_page_interactions.h"

namespace settings_about_page_interactions {
namespace {

using page_navigation::NavigationItemRole;

}  // namespace

ActivateResult HandlePrimaryActivate(const SettingsAboutPageCoordinator& coordinator)
{
    ActivateResult result = {};

    if (coordinator.changelog_open()) {
        // The changelog has no controls; the back gesture leaves it.
        result.handled = true;
        return result;
    }
    if (coordinator.IsRoleFocused(NavigationItemRole::kSettingsAboutChangelogButton)) {
        result.handled = true;
        result.play_activate_cue = true;
        result.intent = ActivateIntent::kOpenChangelog;
        return result;
    }
    if (coordinator.IsRoleFocused(NavigationItemRole::kSettingsAboutBackButton)) {
        // Returns to the Settings hub -- this page is only ever reached from there, so there's
        // no other source to track.
        result.handled = true;
        result.play_activate_cue = true;
        result.intent = ActivateIntent::kShowSettings;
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
        case ActivateIntent::kOpenChangelog:
            if (callbacks.open_changelog) {
                callbacks.open_changelog();
            }
            break;
        case ActivateIntent::kNone:
        default:
            break;
    }
}

FocusMoveResult HandleMoveFocus(SettingsAboutPageCoordinator& coordinator, int delta)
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

}  // namespace settings_about_page_interactions
