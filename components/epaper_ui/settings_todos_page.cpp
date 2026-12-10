#include "epaper_ui/settings_todos_page.h"

#include "render_utils.h"

namespace epaper_ui {

void DrawSettingsTodosPage(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const SettingsTodosPageState& state,
                           const StatusBarState& status_bar_state,
                           const GlobalFooterState& footer_state)
{
    if (framebuffer == nullptr) {
        return;
    }

    FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     {0, 0, portrait_width, portrait_height}, design::color::kWhite);
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);
    // Design S69: title 38/900 at (16,60), first section label at y120, content cut at 712.
    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, 16, 60,
                       state.title_text, design::TypographyRole::kHeadingH1,
                       design::color::kBlack);
    DrawSettingsCardList(framebuffer, raw_width, raw_height, portrait_width, portrait_height, 120,
                         design::layout::kContentCutY, state.list);

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
