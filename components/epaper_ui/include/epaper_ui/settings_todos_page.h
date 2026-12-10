#ifndef EPAPER_UI_SETTINGS_TODOS_PAGE_H_
#define EPAPER_UI_SETTINGS_TODOS_PAGE_H_

#include <cstdint>
#include <string>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/settings_card_list.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// Settings > Features (design S69): CAPTURE / READING / AI / ARCHIVE cards with inline toggles,
// scrolled so the focused row stays visible. (Screen id kSettingsTodos for history: this page
// began as the "Todos" archive settings.)
struct SettingsTodosPageState {
    int navigation_focus_index = -1;
    std::string title_text = "Features";
    SettingsCardListState list = {};

    bool operator==(const SettingsTodosPageState& other) const = default;
};

void DrawSettingsTodosPage(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const SettingsTodosPageState& state,
                           const StatusBarState& status_bar_state,
                           const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_TODOS_PAGE_H_
