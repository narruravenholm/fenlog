#ifndef SETTINGS_ABOUT_PAGE_COORDINATOR_H_
#define SETTINGS_ABOUT_PAGE_COORDINATOR_H_

#include "epaper_ui/settings_about_page.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"

// Settings > About (design S68) with its Changelog sub page (S68d).
class SettingsAboutPageCoordinator {
public:
    SettingsAboutPageCoordinator();

    void Show();
    // On the changelog, Up/Down scroll it instead of moving the focus.
    bool MoveFocus(int delta);
    bool SetFocusIndex(int index);
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const;

    bool OpenChangelog();
    bool CloseChangelog();
    bool changelog_open() const { return changelog_open_; }

    epaper_ui::SettingsAboutPageState BuildState() const;

    const page_navigation::NavigationModel& navigation_model() const { return navigation_model_; }
    const page_navigation::RovingFocus& focus() const { return focus_; }

private:
    page_navigation::NavigationModel navigation_model_ =
        page_navigation::BuildSettingsAboutPageNavigationModel();
    page_navigation::RovingFocus focus_{navigation_model_.item_count, 0};
    bool changelog_open_ = false;
    int changelog_scroll_ = 0;
};

// The bundled changelog shown on the device (keep in step with CHANGELOG.md on each release).
const std::vector<epaper_ui::ChangelogEntry>& BundledChangelog();

#endif  // SETTINGS_ABOUT_PAGE_COORDINATOR_H_
