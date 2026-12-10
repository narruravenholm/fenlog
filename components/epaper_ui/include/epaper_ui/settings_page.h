#ifndef EPAPER_UI_SETTINGS_PAGE_H_
#define EPAPER_UI_SETTINGS_PAGE_H_

#include <cstdint>
#include <string>
#include <string_view>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// Settings hub (design S60): DEVICE Network / Time / Storage / Sounds / Sync, CONTENT Topics /
// Features, HELP About / Manual, as grouped cards with right-hand values. Sounds is an inline
// toggle; Sync runs "Sync now"; Manual replays onboarding; the rest open a sub-page.
inline constexpr int kSettingsMenuItemCount = 9;

enum class SettingsMenuItem : int {
    kNetwork = 0,
    kTime,
    kStorage,
    kSounds,
    kSync,
    kTopics,
    kFeatures,
    kAbout,
    kManual,
};

struct SettingsPageMenuState {
    int selected_index = -1;
    bool sounds_on = false;
    std::string network_value = {};
    std::string time_value = {};
    std::string storage_value = {};
    std::string sync_value = {};
    bool sync_disabled = false;  // greyed: sync needs a server
    std::string topics_value = {};
    std::string about_value = {};

    bool operator==(const SettingsPageMenuState& other) const = default;
};

struct SettingsPageState {
    int navigation_focus_index = -1;
    std::string_view title_text = "Settings";
    SettingsPageMenuState menu = {};

    bool operator==(const SettingsPageState& other) const = default;
};

const char* SettingsMenuItemLabel(int index);
void DrawSettingsPage(uint8_t* framebuffer,
                      int raw_width,
                      int raw_height,
                      int portrait_width,
                      int portrait_height,
                      const SettingsPageState& state,
                      const StatusBarState& status_bar_state,
                      const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_PAGE_H_
