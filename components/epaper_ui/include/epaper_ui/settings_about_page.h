#ifndef EPAPER_UI_SETTINGS_ABOUT_PAGE_H_
#define EPAPER_UI_SETTINGS_ABOUT_PAGE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// One release in the bundled changelog (design S68d).
struct ChangelogEntry {
    std::string heading = {};             // "1.4.0  ·  Dec 2026"
    std::vector<std::string> lines = {};  // "• ..." lines as shown

    bool operator==(const ChangelogEntry& other) const = default;
};

// Settings > About (design S68, software update card hidden: no server) and its Changelog
// sub page (S68d).
struct SettingsAboutPageState {
    int navigation_focus_index = -1;
    std::string version_text = {};
    bool changelog_selected = false;
    bool back_selected = false;
    bool changelog_open = false;
    std::vector<ChangelogEntry> changelog = {};
    int changelog_scroll = 0;  // px

    bool operator==(const SettingsAboutPageState& other) const = default;
};

// Height of the changelog content (for scroll clamping) and of its viewport.
int ChangelogContentHeight(const std::vector<ChangelogEntry>& entries);
inline constexpr int kChangelogViewportHeight = 640;

void DrawSettingsAboutPage(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const SettingsAboutPageState& state,
                           const StatusBarState& status_bar_state,
                           const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_ABOUT_PAGE_H_
