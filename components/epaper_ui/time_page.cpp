#include "epaper_ui/time_page.h"

#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr int kListTop = 120;
// Box x and width inside the manual time card (design S63, absolute x).
constexpr std::array<int, 5> kBoxX = {36, 124, 232, 300, 368};
constexpr std::array<int, 5> kBoxW = {60, 60, 60, 60, 80};

}  // namespace

void DrawTimePage(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const TimePageState& state,
                  const StatusBarState& status_bar_state,
                  const GlobalFooterState& footer_state)
{
    if (framebuffer == nullptr) {
        return;
    }
    const auto fill = [&](const UiRect& r, uint8_t tone) {
        FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height, r,
                         tone);
    };
    fill({0, 0, portrait_width, portrait_height}, design::color::kWhite);
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);
    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, 16, 60,
                       state.title_text, design::TypographyRole::kHeadingH1,
                       design::color::kBlack);

    const int clip = design::layout::kContentCutY;
    DrawSettingsCardList(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                         kListTop, clip, state.list);

    // The manual time block: the list's custom section.
    const std::vector<SettingsCardBlockPlacement> placements =
        SettingsCardListPlacements(kListTop, clip, state.list);
    for (size_t s = 0; s < state.list.sections.size() && s < placements.size(); ++s) {
        if (state.list.sections[s].kind != SettingsCardSectionKind::kCustom) {
            continue;
        }
        const UiRect block = placements[s].block;
        ScopedVerticalClip clip_scope(kListTop, clip);
        constexpr auto kRole = design::TypographyRole::kLabelMediumBlack;
        for (size_t i = 0; i < kBoxX.size(); ++i) {
            const UiRect box = {kBoxX[i], block.y + 20, kBoxW[i], 56};
            const bool focused = static_cast<int>(i) == state.focused_field;
            FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                    portrait_height, box, design::layout::kCornerRadius,
                                    focused ? design::color::kBlack : design::color::kWhite);
            DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                      portrait_height, box, design::layout::kCornerRadius, 2,
                                      design::color::kBlack);
            const std::string& value = state.fields[i];
            DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                               portrait_height, box.x + (box.width - MeasureText(kRole, value)) / 2,
                               box.y + 12, value, kRole,
                               focused ? design::color::kWhite : design::color::kBlack);
        }
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           110 - MeasureText(kRole, ":") / 2, block.y + 30, ":", kRole,
                           design::color::kBlack);
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, 36,
                           block.y + 86, "hh   mm          dd    mm    yyyy",
                           design::TypographyRole::kText14Bold, design::color::kTextSecondary);
    }

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
