#include "settings_page_coordinator.h"

#include "feature_flags.h"

namespace {

using page_navigation::NavigationItemRole;

// Order must match epaper_ui::SettingsMenuItem / kSettingsMenuLabels.
constexpr NavigationItemRole kMenuRoles[epaper_ui::kSettingsMenuItemCount] = {
    NavigationItemRole::kSettingsMenuNetwork,
    NavigationItemRole::kSettingsMenuTime,
    NavigationItemRole::kSettingsMenuStorage,
    NavigationItemRole::kSettingsMenuSounds,
    NavigationItemRole::kSettingsMenuSync,
    NavigationItemRole::kSettingsMenuTopics,
    NavigationItemRole::kSettingsMenuFeatures,
    NavigationItemRole::kSettingsMenuAbout,
    NavigationItemRole::kSettingsManualOnboardingButton,
};

}  // namespace

SettingsPageCoordinator::SettingsPageCoordinator() = default;

void SettingsPageCoordinator::Show()
{
    focus_.Configure(navigation_model_.item_count, 0);
}

bool SettingsPageCoordinator::MoveFocus(int delta)
{
    return focus_.Move(delta);
}

bool SettingsPageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool SettingsPageCoordinator::IsRoleFocused(NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

epaper_ui::SettingsPageState SettingsPageCoordinator::BuildState() const
{
    epaper_ui::SettingsPageState state = {};
    state.navigation_focus_index = focus_.index();
    state.title_text = "Settings";

    state.menu.selected_index = -1;
    for (int index = 0; index < epaper_ui::kSettingsMenuItemCount; ++index) {
        if (IsRoleFocused(kMenuRoles[index])) {
            state.menu.selected_index = index;
            break;
        }
    }

    state.menu.sounds_on = feature_flags::Get().sounds;
    state.menu.network_value = values_.network;
    state.menu.time_value = values_.time;
    state.menu.storage_value = values_.storage;
    state.menu.sync_value = values_.sync;
    state.menu.sync_disabled = !feature_flags::ServerConnected();
    state.menu.topics_value = values_.topics;
    state.menu.about_value = values_.about;
    return state;
}
