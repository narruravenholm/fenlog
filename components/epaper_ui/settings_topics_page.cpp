#include "epaper_ui/settings_topics_page.h"

#include <algorithm>

#include "drawn_icons.h"
#include "render_utils.h"

// Design S67 (Topics hub) and S96/S97 (one section's topics). Absolute 480x800 coordinates.
namespace epaper_ui {
namespace {

constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kWhite = design::color::kWhite;
constexpr uint8_t kGrey = design::color::kSurfaceRaised;
constexpr uint8_t kGreyText = design::color::kTextSecondary;
constexpr int kX = 16;
constexpr int kWidth = 448;
constexpr int kListTop = 120;
constexpr int kClipBottom = design::layout::kContentCutY;

void DrawDashed(uint8_t* fb, int rw, int rh, int pw, int ph, const UiRect& r, uint8_t tone)
{
    constexpr int kDash = 6;
    for (int x = r.x; x < r.right(); x += 2 * kDash) {
        const int w = std::min(kDash, r.right() - x);
        FillPortraitRect(fb, rw, rh, pw, ph, {x, r.y, w, 2}, tone);
        FillPortraitRect(fb, rw, rh, pw, ph, {x, r.bottom() - 2, w, 2}, tone);
    }
    for (int y = r.y; y < r.bottom(); y += 2 * kDash) {
        const int h = std::min(kDash, r.bottom() - y);
        FillPortraitRect(fb, rw, rh, pw, ph, {r.x, y, 2, h}, tone);
        FillPortraitRect(fb, rw, rh, pw, ph, {r.right() - 2, y, 2, h}, tone);
    }
}

}  // namespace

void DrawSettingsTopicsPage(uint8_t* framebuffer,
                            int raw_width,
                            int raw_height,
                            int portrait_width,
                            int portrait_height,
                            const SettingsTopicsPageState& state,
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
    const auto text = [&](int x, int y, const std::string& value, design::TypographyRole role,
                          uint8_t tone) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, x,
                           y, value, role, tone);
    };

    fill({0, 0, portrait_width, portrait_height}, kWhite);
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);
    text(kX, 60, state.title_text, design::TypographyRole::kHeadingH1, kBlack);

    const int card_bottom = DrawSettingsCardList(framebuffer, raw_width, raw_height,
                                                 portrait_width, portrait_height, kListTop,
                                                 kClipBottom, state.list);
    int y = card_bottom + 8;
    int button_y = 0;
    if (state.hub) {
        // Grey note under the card, then the button.
        for (const std::string& line :
             WrapTextToWidth(design::TypographyRole::kText18, state.note_text, kWidth)) {
            text(kX, y, line, design::TypographyRole::kText18, kGreyText);
            y += 24;
        }
        button_y = card_bottom + 110;
    } else {
        if (!state.suggested.empty()) {
            text(20, y, "SUGGESTED BY THE AI", design::TypographyRole::kText14Bold, kGreyText);
            y += 22;
            for (size_t i = 0; i < state.suggested.size(); ++i) {
                const SettingsTopicsSuggestedRow& row = state.suggested[i];
                const UiRect r = {kX, y, kWidth, 62};
                const bool selected = static_cast<int>(i) == state.selected_suggested;
                if (selected) {
                    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                            portrait_height, r, 4, kBlack);
                }
                DrawDashed(framebuffer, raw_width, raw_height, portrait_width, portrait_height, r,
                           kGreyText);
                const uint8_t ink = selected ? kWhite : kBlack;
                const EmbeddedImageAsset* sparkles = drawn_icons::Get(DrawnIconId::kSparkles);
                if (sparkles != nullptr) {
                    DrawScaledPortraitMonoAsset(framebuffer, raw_width, raw_height,
                                                portrait_width, portrait_height,
                                                {r.x + 16, r.y + 13, 36, 36}, sparkles, ink);
                }
                text(r.x + 64, r.y + 17,
                     FitLabelText(design::TypographyRole::kText21Bold, row.label, 200),
                     design::TypographyRole::kText21Bold, ink);
                text(r.right() - 16 - MeasureText(design::TypographyRole::kText16, row.value),
                     r.y + 20, row.value, design::TypographyRole::kText16,
                     selected ? kWhite : kGreyText);
                y += 62 + 8;
            }
            y -= 8;
        }
        button_y = y + 28;
    }

    // "+ Add by voice": grey button with a 2 px border, black when focused.
    const UiRect button = {kX, std::min(button_y, kClipBottom - 52), kWidth, 52};
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            button, 4, state.add_selected ? kBlack : kGrey);
    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              button, 4, 2, kBlack);
    const std::string label = "+ Add by voice";
    text(button.x + (button.width - MeasureText(design::TypographyRole::kBody, label)) / 2,
         button.y + 12, label, design::TypographyRole::kBody,
         state.add_selected ? kWhite : kBlack);

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
