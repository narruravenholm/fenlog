#ifndef SETTINGS_PAGE_COORDINATOR_H_
#define SETTINGS_PAGE_COORDINATOR_H_

#include <string>

#include "epaper_ui/settings_page.h"
#include "page_navigation/navigation_model.h"
#include "page_navigation/roving_focus.h"

// Settings hub (design S60): grouped cards DEVICE / CONTENT / HELP with right-hand values.
class SettingsPageCoordinator {
public:
    // Right-hand row values, filled by the runtime from the owning services.
    struct Values {
        std::string network;
        std::string time;
        std::string storage;
        std::string sync;
        std::string topics;
        std::string about;
    };

    SettingsPageCoordinator();

    void Show();
    bool MoveFocus(int delta);
    bool SetFocusIndex(int index);
    bool IsRoleFocused(page_navigation::NavigationItemRole role) const;

    void SetValues(Values values) { values_ = std::move(values); }
    epaper_ui::SettingsPageState BuildState() const;

    const page_navigation::NavigationModel& navigation_model() const { return navigation_model_; }
    const page_navigation::RovingFocus& focus() const { return focus_; }

private:
    page_navigation::NavigationModel navigation_model_ =
        page_navigation::BuildSettingsPageNavigationModel();
    page_navigation::RovingFocus focus_{navigation_model_.item_count, 0};
    Values values_ = {};
};

#endif  // SETTINGS_PAGE_COORDINATOR_H_
