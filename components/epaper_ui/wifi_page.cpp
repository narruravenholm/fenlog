#include "epaper_ui/wifi_page.h"

#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr int kListTop = 120;
constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kGreyText = design::color::kTextSecondary;

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find('\n', start);
        out.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return out;
}

}  // namespace

void DrawWifiPage(uint8_t* framebuffer,
                  int raw_width,
                  int raw_height,
                  int portrait_width,
                  int portrait_height,
                  const WifiPageState& state,
                  const StatusBarState& status_bar_state,
                  const GlobalFooterState& footer_state)
{
    if (framebuffer == nullptr) {
        return;
    }
    const auto text = [&](int x, int y, const std::string& value, design::TypographyRole role,
                          uint8_t tone) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, x,
                           y, value, role, tone);
    };
    FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     {0, 0, portrait_width, portrait_height}, design::color::kWhite);
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);
    text(16, 60, state.title_text, design::TypographyRole::kHeadingH1, kBlack);

    const int clip = design::layout::kContentCutY;
    DrawSettingsCardList(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                         kListTop, clip, state.list);

    if (state.server_page) {
        const std::vector<SettingsCardBlockPlacement> placements =
            SettingsCardListPlacements(kListTop, clip, state.list);
        ScopedVerticalClip clip_scope(kListTop, clip);
        int custom = 0;
        for (size_t s = 0; s < state.list.sections.size() && s < placements.size(); ++s) {
            if (state.list.sections[s].kind != SettingsCardSectionKind::kCustom) {
                continue;
            }
            const UiRect block = placements[s].block;
            if (custom == 0) {
                // "WITH GEMINI KEY ONLY": check / dash list, 18/600 at 30 px pitch.
                int y = block.y + 4;
                for (const WifiFeatureLine& line : state.key_only_features) {
                    const uint8_t tone = line.available ? kBlack : kGreyText;
                    text(24, y, line.available ? "\xE2\x9C\x93" : "\xE2\x80\x94",
                         design::TypographyRole::kText18Bold, tone);
                    text(52, y, line.text, design::TypographyRole::kText18, tone);
                    if (!line.available) {
                        const int w = MeasureText(design::TypographyRole::kText18, line.text);
                        FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                         portrait_height, {52, y + 12, w, 1}, tone);
                    }
                    y += 30;
                }
            } else {
                // "SET UP A SERVER": QR to the guide plus its caption.
                DrawQrCode(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           {block.x + 16, block.y + 17, 196, 196}, state.guide_qr);
                int y = block.y + 69;
                for (const std::string& line : Lines(state.guide_text)) {
                    const int w = MeasureText(design::TypographyRole::kText17, line);
                    text(236 + (220 - w) / 2, y, line, design::TypographyRole::kText17, kBlack);
                    y += 23;
                }
            }
            ++custom;
        }
    }

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
