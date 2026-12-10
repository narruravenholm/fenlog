#include "settings_about_page_coordinator.h"

#include <algorithm>
#include <cstdio>

#include "esp_app_desc.h"

namespace {

constexpr int kScrollStep = 108;  // four changelog lines

}  // namespace

const std::vector<epaper_ui::ChangelogEntry>& BundledChangelog()
{
    static const std::vector<epaper_ui::ChangelogEntry> kEntries = {
        {"1.4.0  \xC2\xB7  Dec 2026",
         {"\xE2\x80\xA2 Every screen rebuilt to the new design",
          "\xE2\x80\xA2 Features: switch sections on or off",
          "\xE2\x80\xA2 Time: 24-hour clock, set from internet",
          "\xE2\x80\xA2 Topics per section, filed by the AI",
          "\xE2\x80\xA2 Network page, Gemini key only mode"}},
        {"1.3.0  \xC2\xB7  Dec 2026",
         {"\xE2\x80\xA2 Reminders with alarm on the device",
          "\xE2\x80\xA2 Shopping list with AI categories",
          "\xE2\x80\xA2 Todos by due day, Unsorted list",
          "\xE2\x80\xA2 First setup screen with QR codes"}},
        {"1.0.0  \xC2\xB7  Sep 2026",
         {"\xE2\x80\xA2 First stable release",
          "  (based on Chroninkle)"}},
    };
    return kEntries;
}

SettingsAboutPageCoordinator::SettingsAboutPageCoordinator() = default;

void SettingsAboutPageCoordinator::Show()
{
    changelog_open_ = false;
    changelog_scroll_ = 0;
    focus_.Configure(navigation_model_.item_count, 0);
}

bool SettingsAboutPageCoordinator::MoveFocus(int delta)
{
    if (delta == 0) {
        return false;
    }
    if (changelog_open_) {
        const int max_scroll = std::max(
            0, epaper_ui::ChangelogContentHeight(BundledChangelog()) -
                   epaper_ui::kChangelogViewportHeight);
        const int next = std::clamp(changelog_scroll_ + delta * kScrollStep, 0, max_scroll);
        if (next == changelog_scroll_) {
            return false;
        }
        changelog_scroll_ = next;
        return true;
    }
    return focus_.Move(delta);
}

bool SettingsAboutPageCoordinator::SetFocusIndex(int index)
{
    return focus_.SetIndex(index);
}

bool SettingsAboutPageCoordinator::IsRoleFocused(page_navigation::NavigationItemRole role) const
{
    return navigation_model_.IsRoleSelected(focus_.index(), role);
}

bool SettingsAboutPageCoordinator::OpenChangelog()
{
    if (changelog_open_) {
        return false;
    }
    changelog_open_ = true;
    changelog_scroll_ = 0;
    return true;
}

bool SettingsAboutPageCoordinator::CloseChangelog()
{
    if (!changelog_open_) {
        return false;
    }
    changelog_open_ = false;
    return true;
}

epaper_ui::SettingsAboutPageState SettingsAboutPageCoordinator::BuildState() const
{
    epaper_ui::SettingsAboutPageState state = {};
    state.navigation_focus_index = focus_.index();

    // esp_app_desc_t::version is a fixed 32-byte field; 48 bytes leave room for "Version ".
    char version_buffer[48] = {};
    std::snprintf(version_buffer, sizeof(version_buffer), "Version %s",
                  esp_app_get_description()->version);
    state.version_text = version_buffer;
    state.changelog_selected =
        IsRoleFocused(page_navigation::NavigationItemRole::kSettingsAboutChangelogButton);
    state.back_selected =
        IsRoleFocused(page_navigation::NavigationItemRole::kSettingsAboutBackButton);
    state.changelog_open = changelog_open_;
    if (changelog_open_) {
        state.changelog = BundledChangelog();
        state.changelog_scroll = changelog_scroll_;
    }
    return state;
}
