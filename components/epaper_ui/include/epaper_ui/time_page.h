#ifndef EPAPER_UI_TIME_PAGE_H_
#define EPAPER_UI_TIME_PAGE_H_

#include <array>
#include <cstdint>
#include <string>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/settings_card_list.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// Settings > Time (design S63): CLOCK and TIME SOURCE cards, a MANUAL TIME block with five boxes
// (hh mm : dd mm yyyy), a Save button and a grey note. `list` holds all sections; the manual time
// block is its custom section, drawn here.
struct TimePageState {
    int navigation_focus_index = -1;
    std::string title_text = "Time";
    SettingsCardListState list = {};
    std::array<std::string, 5> fields = {};  // hh, mm, dd, mm, yyyy
    int focused_field = -1;                   // 0..4, -1 = none

    bool operator==(const TimePageState& other) const = default;
};

void DrawTimePage(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const TimePageState& state,
                  const StatusBarState& status_bar_state,
                  const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_TIME_PAGE_H_
