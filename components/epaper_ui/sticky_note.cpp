#include "epaper_ui/sticky_note.h"

#include <algorithm>
#include <array>
#include <string>

#include "epaper_ui/font_renderer.h"
#include "epaper_ui/scroll_container.h"
#include "epaper_ui/status_bar.h"
#include "generated_epaper_icons.h"
#include "drawn_icons.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

// Footer controls in draw / focus order: Close, Prev (chevron-left), Next (chevron-right).
const std::array<const EmbeddedImageAsset*, kStickyNoteControlCount> kControlIcons = {
    &epaper_icons::kClose,
    &epaper_icons::kDelete,
    &epaper_icons::kChevronLeft,
    &epaper_icons::kChevronRight,
};
constexpr std::array<StickyNoteControl, kStickyNoteControlCount> kControlSelections = {
    StickyNoteControl::kClose,
    StickyNoteControl::kDelete,
    StickyNoteControl::kPrev,
    StickyNoteControl::kNext,
};


struct Layout {
    UiRect panel = {};
    UiRect content = {};  // body area (inside padding, above the footer row)
    int footer_y = 0;
    std::array<UiRect, kStickyNoteControlCount> controls = {};  // close, prev, next
};

// Design S26 "Follow up" (absolute 480x800 coordinates): card 24,120 432x600 with a 3 px border
// and a 12 px black shadow; text box 40,240 400x370; four 86x72 tiles at y 632.
constexpr int kCardX = 24;
constexpr int kCardY = 120;
constexpr int kCardW = 432;
constexpr int kCardH = 600;
constexpr int kBoxX = 40;
constexpr int kBoxY = 240;
constexpr int kBoxW = 400;
constexpr int kBoxH = 370;
constexpr int kTileY = 632;
constexpr int kTileW = 86;
constexpr int kTileH = 72;
constexpr std::array<int, kStickyNoteControlCount> kTileX = {40, 136, 258, 354};
constexpr int kBodyLine = 32;
constexpr int kBodyTextX = 60;
constexpr int kBodyTextW = 350;
constexpr int kBodyTop = 258;
constexpr int kBodyLines = 10;

Layout ComputeLayout(int portrait_width, int portrait_height, const StickyNoteStyle& style)
{
    (void)portrait_width;
    (void)portrait_height;
    (void)style;
    Layout layout = {};
    layout.panel = {kCardX, kCardY, kCardW, kCardH};
    layout.content = {kBoxX, kBoxY, kBoxW, kBoxH};
    layout.footer_y = kTileY;
    for (int i = 0; i < kStickyNoteControlCount; ++i) {
        layout.controls[static_cast<size_t>(i)] = {kTileX[static_cast<size_t>(i)], kTileY, kTileW,
                                                   kTileH};
    }
    return layout;
}

std::string CounterText(const StickyNoteState& state)
{
    const int total = std::max(0, state.sticky_count);
    const int current = total > 0 ? std::clamp(state.active_index, 0, total - 1) + 1 : 0;
    return std::to_string(current) + " / " + std::to_string(total);
}

// The transcript scroll-container region: below the top row (date + follow-up counter) and header,
// filling the rest of the content area above the footer. The top row is always present (the counter
// shows even when there is no date).
UiRect BodyRegion(const Layout& layout, const StickyNoteStyle& style)
{
    (void)style;
    return layout.content;
}

}  // namespace

UiRect StickyNotePanelBounds(int portrait_width, int portrait_height, const StickyNoteStyle& style)
{
    return ComputeLayout(portrait_width, portrait_height, style).panel;
}

UiRect StickyNoteContentBounds(int portrait_width,
                               int portrait_height,
                               const StickyNoteStyle& style)
{
    return ComputeLayout(portrait_width, portrait_height, style).content;
}

UiRect StickyNoteBodyBounds(int portrait_width,
                            int portrait_height,
                            const StickyNoteStyle& style)
{
    const Layout layout = ComputeLayout(portrait_width, portrait_height, style);
    return BodyRegion(layout, style);
}

StickyNoteControlRects StickyNoteControlBounds(int portrait_width,
                                               int portrait_height,
                                               const StickyNoteStyle& style)
{
    const Layout layout = ComputeLayout(portrait_width, portrait_height, style);
    return {layout.controls[0], layout.controls[1], layout.controls[2], layout.controls[3]};
}

int StickyNoteBodyOverflowLines(const StickyNoteState& state)
{
    if (state.sticky_count <= 0) {
        return 0;
    }
    const int total = static_cast<int>(
        WrapTextToWidth(design::TypographyRole::kLabelSmall, state.body_text, kBodyTextW).size());
    return std::max(0, total - kBodyLines);
}

bool StickyNoteControlDisabled(const StickyNoteState& state, StickyNoteControl control)
{
    if (control == StickyNoteControl::kPrev) {
        return state.active_index <= 0;
    }
    if (control == StickyNoteControl::kNext) {
        return state.active_index >= state.sticky_count - 1;
    }
    return false;
}

bool HitTestStickyNoteControl(int portrait_width,
                              int portrait_height,
                              const StickyNoteState& state,
                              const StickyNoteStyle& style,
                              int x,
                              int y,
                              StickyNoteControl* control)
{
    if (control != nullptr) {
        *control = StickyNoteControl::kNone;
    }
    if (!state.visible) {
        return false;
    }
    const Layout layout = ComputeLayout(portrait_width, portrait_height, style);
    for (int index = 0; index < kStickyNoteControlCount; ++index) {
        if (layout.controls[index].Contains(x, y)) {
            if (control != nullptr) {
                *control = kControlSelections[index];
            }
            return true;
        }
    }
    return false;
}

void DrawStickyNote(uint8_t* framebuffer,
                    int raw_width,
                    int raw_height,
                    int portrait_width,
                    int portrait_height,
                    const StickyNoteState& state,
                    const StickyNoteStyle& style)
{
    if (!state.visible || framebuffer == nullptr) {
        return;
    }
    (void)style;
    constexpr uint8_t kBlack = design::color::kBlack;
    constexpr uint8_t kWhite = design::color::kWhite;
    constexpr uint8_t kGrey = design::color::kSurfaceRaised;
    constexpr uint8_t kGreyText = design::color::kTextSecondary;
    const auto fill = [&](const UiRect& r, uint8_t tone) {
        FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height, r, tone);
    };
    const auto text = [&](int x, int y, const std::string& value, design::TypographyRole role,
                          uint8_t tone) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, x, y,
                           value, role, tone);
    };
    const auto right = [&](int right_x, int y, const std::string& value,
                           design::TypographyRole role, uint8_t tone) {
        text(right_x - MeasureText(role, value), y, value, role, tone);
    };
    const auto icon = [&](int x, int y, int size, const EmbeddedImageAsset* asset, uint8_t tone) {
        if (asset != nullptr) {
            DrawScaledPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width,
                                        portrait_height, {x, y, size, size}, asset, tone);
        }
    };

    // The page behind is dimmed with a light diagonal hatch; the title stays.
    const int top = StatusBarHeight();
    fill({0, top, portrait_width, portrait_height - top}, kWhite);
    for (int y = top; y < portrait_height; ++y) {
        for (int x = 0; x < portrait_width; ++x) {
            if (((x + y) & 15) == 0 && (x & 1) == 0) {
                DrawPortraitPixel(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, x, y, true);
            }
        }
    }
    const std::string title = "Follow up";
    fill({16, 62, MeasureText(design::TypographyRole::kHeadingH1, title), 40}, kWhite);
    text(16, 60, title, design::TypographyRole::kHeadingH1, kBlack);

    // Card with a hard 12 px shadow.
    fill({kCardX + 12, kCardY + 12, kCardW, kCardH}, kBlack);
    fill({kCardX, kCardY, kCardW, kCardH}, kWhite);
    DrawPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       {kCardX, kCardY, kCardW, kCardH}, 3, kBlack);

    // Date + counter, then a 2 px rule.
    if (!state.date_text.empty()) {
        text(46, 138, state.date_text, design::TypographyRole::kLabelMediumBlack, kBlack);
    }
    right(434, 140, CounterText(state), design::TypographyRole::kLabelSmallBold, kGreyText);
    fill({46, 178, 388, 2}, kBlack);

    const auto tile = [&](int index, const EmbeddedImageAsset* asset) {
        const UiRect r = {kTileX[static_cast<size_t>(index)], kTileY, kTileW, kTileH};
        const StickyNoteControl control = kControlSelections[static_cast<size_t>(index)];
        const bool disabled = state.sticky_count > 0 && StickyNoteControlDisabled(state, control);
        const bool selected = !disabled && state.selected_control == control;
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                                r, 4, selected ? kBlack : kGrey);
        DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, r, 4, 2, kBlack);
        icon(r.x + 25, r.y + 18, 36, asset, selected ? kWhite : kBlack);
        if (disabled) {
            // Greyed: clear every other icon pixel (the same checkerboard as grey text).
            for (int py = r.y + 18; py < r.y + 54; ++py) {
                for (int px = r.x + 25; px < r.x + 61; ++px) {
                    if (((px + py) & 1) != 0) {
                        DrawPortraitPixel(framebuffer, raw_width, raw_height, portrait_width,
                                          portrait_height, px, py, false);
                    }
                }
            }
        }
    };
    const EmbeddedImageAsset* home = &epaper_icons::kHome;

    if (state.sticky_count <= 0) {
        // Design S29: sparkles, "All caught up", and only the Home tile.
        icon(218, 330, 44, drawn_icons::Get(DrawnIconId::kSparkles), kBlack);
        const std::string t1 = "All caught up";
        const std::string t2 = "No follow-ups pinned";
        text(kCardX + (kCardW - MeasureText(design::TypographyRole::kLabelMediumBlack, t1)) / 2,
             386, t1, design::TypographyRole::kLabelMediumBlack, kBlack);
        text(kCardX + (kCardW - MeasureText(design::TypographyRole::kLabelSmall, t2)) / 2, 430,
             t2, design::TypographyRole::kLabelSmall, kGreyText);
        tile(0, home);
        return;
    }

    // Header row: transcript + pin icons, tag, time and duration on the right.
    icon(46, 192, 36, state.header.icon_asset, kBlack);
    icon(86, 192, 36, state.header.tag_icon_asset, kBlack);
    text(130, 195, state.header.tag_text, design::TypographyRole::kLabelMediumBlack, kBlack);
    std::string when = state.header.time_text;
    if (!state.header.minute_seconds_text.empty()) {
        when += (when.empty() ? "" : " \xC2\xB7 ") + state.header.minute_seconds_text;
    }
    right(434, 197, when, design::TypographyRole::kLabelSmallBold, kGreyText);

    // Text box: 2 px border, 4 px when focused; scrollbar when it overflows.
    const bool focused = state.scroll_focused || state.scroll_active;
    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              {kBoxX, kBoxY, kBoxW, kBoxH}, 4, focused ? 4 : 2, kBlack);
    const std::vector<std::string> lines =
        WrapTextToWidth(design::TypographyRole::kLabelSmall, state.body_text, kBodyTextW);
    const int total = static_cast<int>(lines.size());
    const int max_first = std::max(0, total - kBodyLines);
    const int first = max_first * std::clamp(state.scroll_position_percent, 0, 100) / 100;
    const int glyph_offset = (kBodyLine - LineHeight(design::TypographyRole::kLabelSmall)) / 2;
    for (int i = first; i < std::min(total, first + kBodyLines); ++i) {
        text(kBodyTextX, kBodyTop + (i - first) * kBodyLine + glyph_offset,
             lines[static_cast<size_t>(i)], design::TypographyRole::kLabelSmall, kBlack);
    }
    if (max_first > 0) {
        constexpr int kTrackY = 254;
        constexpr int kTrackH = 342;
        const int thumb_h = std::max(24, kTrackH * kBodyLines / total);
        const int thumb_y = kTrackY + (kTrackH - thumb_h) * first / max_first;
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                                {422, kTrackY, 4, kTrackH}, 2, kGrey);
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                                {421, thumb_y, 6, thumb_h}, 3, kBlack);
    }

    tile(0, home);
    tile(1, &epaper_icons::kDelete);
    tile(2, &epaper_icons::kChevronLeft);
    tile(3, &epaper_icons::kChevronRight);
}

}  // namespace epaper_ui
