#include "epaper_ui/settings_about_page.h"

#include <algorithm>
#include <array>

#include "drawn_icons.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

using design::TypographyRole;
constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kWhite = design::color::kWhite;
constexpr uint8_t kGreyText = design::color::kTextSecondary;

constexpr std::array<const char*, 5> kCredits = {
    "Fenlog is a fork of Chroninkle by",
    "Craig Richards (mach1na), which",
    "grew out of Followup by Alex Vong",
    "(ALXV Labs). Thank you to both for",
    "the design and code Fenlog builds on.",
};

// Design S68 geometry. The software update card (y 418-566) needs a server, so it is hidden and
// the two buttons move up into its place.
constexpr int kChangelogY = 418;
constexpr int kBackY = 494;
constexpr int kButtonHeight = 56;

// S68d changelog geometry.
constexpr int kChangelogTop = 140;
constexpr int kHeadingToLines = 32;
constexpr int kLinePitch = 27;
constexpr int kEntryGap = 13;

}  // namespace

int ChangelogContentHeight(const std::vector<ChangelogEntry>& entries)
{
    int height = 0;
    for (const ChangelogEntry& entry : entries) {
        height += kHeadingToLines + static_cast<int>(entry.lines.size()) * kLinePitch + kEntryGap;
    }
    return height;
}

void DrawSettingsAboutPage(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const SettingsAboutPageState& state,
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
    const auto text = [&](int x, int y, const std::string& value, TypographyRole role,
                          uint8_t tone) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, x,
                           y, value, role, tone);
    };
    const auto button = [&](const UiRect& r, bool selected) {
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                portrait_height, r, design::layout::kCornerRadius,
                                selected ? kBlack : design::color::kGrayLight);
        DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, r, design::layout::kCornerRadius, 2, kBlack);
    };
    fill({0, 0, portrait_width, portrait_height}, kWhite);
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);

    if (state.changelog_open) {
        text(16, 60, "Changelog", TypographyRole::kLabelMediumBlack, kBlack);
        text(16, 96, "Fenlog \xC2\xB7 what changed", TypographyRole::kText16, kGreyText);
        fill({16, 124, 448, 2}, kBlack);
        const int content = ChangelogContentHeight(state.changelog);
        const int bottom = kChangelogTop + kChangelogViewportHeight;
        {
            ScopedVerticalClip clip(kChangelogTop, bottom);
            int y = kChangelogTop - state.changelog_scroll;
            for (const ChangelogEntry& entry : state.changelog) {
                text(16, y, entry.heading, TypographyRole::kText21Black, kBlack);
                y += kHeadingToLines;
                for (const std::string& line : entry.lines) {
                    text(16, y, line, TypographyRole::kText18, kBlack);
                    y += kLinePitch;
                }
                y += kEntryGap;
            }
        }
        if (content > kChangelogViewportHeight) {
            const int track = kChangelogViewportHeight;
            const int thumb = std::max(24, track * track / content);
            const int max_scroll = content - track;
            const int offset =
                max_scroll > 0 ? (track - thumb) * state.changelog_scroll / max_scroll : 0;
            fill({470, kChangelogTop, 4, track}, design::color::kGrayLight);
            fill({470, kChangelogTop + offset, 4, thumb}, kBlack);
        }
        // Back hint tab at the right edge, next to the button below power (S68d).
        fill({476, 132, 4, 44}, kBlack);
        return;
    }

    text(16, 68, "About", TypographyRole::kHeadingH1, kBlack);
    text(16, 144, state.version_text, TypographyRole::kLabelSmallBold, kBlack);
    int y = 202;
    for (const char* line : kCredits) {
        text(16, y, line, TypographyRole::kLabelSmall, kBlack);
        y += 32;
    }
    text(16, 378, "Licensed under GNU GPLv3.", TypographyRole::kText18, kGreyText);

    // Changelog button: book icon + label, black when focused.
    {
        const UiRect r = {16, kChangelogY, 448, kButtonHeight};
        const bool sel = state.changelog_selected;
        button(r, sel);
        const uint8_t tone = sel ? kWhite : kBlack;
        DrawPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              150, kChangelogY + 14, drawn_icons::Get(DrawnIconId::kBook), tone);
        text(186, kChangelogY + 13, "Changelog", TypographyRole::kLabelSmall, tone);
    }
    {
        const UiRect r = {16, kBackY, 448, kButtonHeight};
        const bool sel = state.back_selected;
        button(r, sel);
        const int w = MeasureText(TypographyRole::kText21, "Back");
        text(16 + (448 - w) / 2, kBackY + 14, "Back", TypographyRole::kText21,
             sel ? kWhite : kBlack);
    }

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
