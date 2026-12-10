#include "epaper_ui/onboarding_page.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "asset_types.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr auto kTitleRole = design::TypographyRole::kHeadingH2;
constexpr auto kBodyRole = design::TypographyRole::kBody;
constexpr int kTitleBodyGap = design::spacing::k16;
constexpr int kBodyLineGap = design::spacing::k4;
constexpr int kBodyImageGap = design::spacing::k24;
constexpr int kMargin = design::spacing::k16;
constexpr int kAsideGap = design::spacing::k16;
constexpr int kAsideTextGap = 12;  // design S02-5/6: text 12 px right of the QR / tile
constexpr int kAsideQrSize = 104;
constexpr int kAsideTileSize = 52;
constexpr auto kAsideTitleRole = design::TypographyRole::kText21Bold;
constexpr auto kAsideDetailRole = design::TypographyRole::kText17;

struct Canvas {
    uint8_t* fb;
    int rw;
    int rh;
    int pw;
    int ph;

    void Fill(const UiRect& rect, uint8_t tone) const
    {
        FillPortraitRect(fb, rw, rh, pw, ph, rect, tone);
    }
    void Text(int x, int y, const std::string& text, design::TypographyRole role,
              uint8_t tone = design::color::kTextPrimary) const
    {
        DrawTypographyText(fb, rw, rh, pw, ph, x, y, text, role, tone);
    }
    void Border(const UiRect& rect, int thickness) const
    {
        DrawPortraitBorder(fb, rw, rh, pw, ph, rect, thickness, design::color::kBlack);
    }
};

// Wrapped paragraph; returns the y below the last line.
int DrawParagraph(const Canvas& c, int x, int y, int width, const std::string& text,
                  design::TypographyRole role, uint8_t tone = design::color::kTextPrimary)
{
    for (const std::string& line : WrapTextToWidth(role, text, width)) {
        c.Text(x, y, line, role, tone);
        y += LineHeight(role);
    }
    return y;
}

// Returns the y below the aside block.
int DrawAside(const Canvas& c, int y, const OnboardingAsideState& aside, int content_width)
{
    int left_size = 0;
    if (aside.qr.size > 0) {
        left_size = kAsideQrSize;
        DrawQrCode(c.fb, c.rw, c.rh, c.pw, c.ph, {kMargin, y, left_size, left_size}, aside.qr);
    } else if (aside.icon != nullptr) {
        left_size = kAsideTileSize;
        c.Fill({kMargin, y, left_size, left_size}, design::color::kBlack);
        DrawPortraitMonoAsset(c.fb, c.rw, c.rh, c.pw, c.ph,
                              kMargin + (left_size - aside.icon->width) / 2,
                              y + (left_size - aside.icon->height) / 2, aside.icon,
                              design::color::kWhite);
    }
    const int text_x = kMargin + left_size + (left_size > 0 ? kAsideTextGap : 0);
    const int text_width = std::max(0, kMargin + content_width - text_x);
    int text_y = y;
    if (!aside.title.empty()) {
        text_y = DrawParagraph(c, text_x, text_y, text_width, aside.title, kAsideTitleRole);
    }
    if (!aside.subtitle.empty()) {
        text_y = DrawParagraph(c, text_x, text_y, text_width, aside.subtitle, kAsideDetailRole,
                               design::color::kTextSecondary) +
                 8;
    }
    if (!aside.detail.empty()) {
        text_y = DrawParagraph(c, text_x, text_y, text_width, aside.detail, kAsideDetailRole);
    }
    if (!aside.detail_note.empty()) {
        text_y = DrawParagraph(c, text_x, text_y, text_width, aside.detail_note, kAsideDetailRole,
                               design::color::kTextSecondary);
    }
    return std::max(y + left_size, text_y);
}

void DrawStepBadge(const Canvas& c, int y, const char* number, const std::string& label)
{
    // Design S00: round 30 px badge, 20/900 number, 21/700 label at x 58.
    constexpr int kBadge = 30;
    FillRoundedPortraitRect(c.fb, c.rw, c.rh, c.pw, c.ph, {kMargin, y, kBadge, kBadge}, kBadge / 2,
                            design::color::kBlack);
    const auto role = design::TypographyRole::kText21Black;
    c.Text(kMargin + (kBadge - MeasureText(role, number)) / 2, y + 2, number, role,
           design::color::kWhite);
    c.Text(58, y + 1, label, design::TypographyRole::kText21Bold);
}

// "Set up Fenlog": design S00 (positions from the board, 480x800 portrait).
void DrawFirstSetup(const Canvas& c, const FirstSetupState& setup)
{
    const int width = c.pw - (2 * kMargin);
    const auto grey = design::TypographyRole::kText17;
    c.Text(kMargin, 40, "Set up Fenlog", design::TypographyRole::kHeadingH1);
    c.Text(kMargin, 92, "Nothing configured yet.", design::TypographyRole::kText18,
           design::color::kTextSecondary);

    DrawStepBadge(c, 152, "1", "Join this Wi-Fi on your phone");
    const UiRect card = {kMargin, 192, width, 236};
    DrawRoundedPortraitBorder(c.fb, c.rw, c.rh, c.pw, c.ph, card, design::layout::kCornerRadius, 2,
                              design::color::kBlack);
    DrawQrCode(c.fb, c.rw, c.rh, c.pw, c.ph, {card.x + 12, card.y + 12, 212, 212}, setup.wifi_qr);
    const int info_x = card.x + 236;
    const int info_w = card.right() - 12 - info_x;
    c.Text(info_x, card.y + 22, FitLabelText(design::TypographyRole::kLabelSmallBlack,
                                             setup.ap_ssid, info_w),
           design::TypographyRole::kLabelSmallBlack);
    int y = card.y + 56;
    y = DrawParagraph(c, info_x, y, info_w, "no password", grey, design::color::kTextSecondary);
    DrawParagraph(c, info_x, y + LineHeight(grey), info_w, "Scan with the camera to join.", grey,
                  design::color::kTextSecondary);

    DrawStepBadge(c, 448, "2", "Open in the browser");
    const UiRect address = {kMargin, 488, width, 60};
    FillRoundedPortraitRect(c.fb, c.rw, c.rh, c.pw, c.ph, address, design::layout::kCornerRadius,
                            design::color::kBlack);
    const auto address_role = design::TypographyRole::kLabelMediumBlack;
    c.Text(address.x + (address.width - MeasureText(address_role, setup.primary_address)) / 2,
           address.y + 14, setup.primary_address, address_role, design::color::kWhite);
    if (!setup.fallback_address.empty()) {
        const std::string fallback = "or  " + setup.fallback_address;
        c.Text(kMargin + (width - MeasureText(grey, fallback)) / 2, 556, fallback, grey,
               design::color::kTextSecondary);
    }

    DrawStepBadge(c, 594, "3", "Add Wi-Fi, server, time zone");
    c.Text(kMargin, 632, "Fenlog restarts and opens Home.", grey, design::color::kTextSecondary);

    // Status line, centred: a drawn dot (the font has no large bullet) and the text.
    const auto status_role = design::TypographyRole::kText18Bold;
    constexpr int kDot = 10;
    constexpr int kDotGap = 12;
    const int text_w = MeasureText(status_role, setup.status_text);
    const int start_x = kMargin + (width - (kDot + kDotGap + text_w)) / 2;
    FillRoundedPortraitRect(c.fb, c.rw, c.rh, c.pw, c.ph,
                            {start_x, 700 + (LineHeight(status_role) - kDot) / 2, kDot, kDot},
                            kDot / 2, design::color::kBlack);
    c.Text(start_x + kDot + kDotGap, 700, setup.status_text, status_role);
}

CarouselStyle Style()
{
    return {};
}

}  // namespace

void DrawOnboardingPage(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        const OnboardingPageState& state,
                        const StatusBarState& status_bar_state)
{
    if (framebuffer == nullptr) {
        return;
    }

    FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     {0, 0, portrait_width, portrait_height}, design::color::kWhite);
    const Canvas canvas = {framebuffer, raw_width, raw_height, portrait_width, portrait_height};
    if (state.first_setup.visible) {
        DrawFirstSetup(canvas, state.first_setup);
        return;
    }
    DrawStatusBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  status_bar_state);

    const CarouselStyle style = Style();
    const UiRect content = CarouselContentBounds(portrait_width, portrait_height, style);

    // Active slide: title over a wrapped body paragraph, top-aligned in the content slot.
    int cursor_y = content.y;
    if (!state.slide_title.empty() && !content.IsEmpty()) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           content.x, cursor_y, state.slide_title, kTitleRole,
                           design::color::kTextPrimary);
        cursor_y += LineHeight(kTitleRole) + kTitleBodyGap;
    }
    if (!state.slide_body.empty() && !content.IsEmpty()) {
        const int body_line_height = LineHeight(kBodyRole);
        const std::vector<std::string> lines =
            WrapTextToWidth(kBodyRole, state.slide_body, content.width);
        for (const std::string& line : lines) {
            if (cursor_y + body_line_height > content.bottom()) {
                break;
            }
            DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                               content.x, cursor_y, line, kBodyRole, design::color::kTextPrimary);
            cursor_y += body_line_height + kBodyLineGap;
        }
    }

    if (state.aside.visible && !content.IsEmpty()) {
        cursor_y = DrawAside(canvas, cursor_y + kAsideGap, state.aside, content.width);
    }

    // Slide illustration pinned to the bottom of the content slot (which already sits 16px above the
    // carousel controls), aspect-fit into the remaining width/height and centered horizontally.
    if (state.slide_image != nullptr && state.slide_image->width > 0 &&
        state.slide_image->height > 0 && !content.IsEmpty()) {
        cursor_y += kBodyImageGap;  // minimum gap below the body
        const int avail_w = content.width;
        const int avail_h = std::max(0, content.bottom() - cursor_y);
        if (avail_w > 0 && avail_h > 0) {
            const int iw = state.slide_image->width;
            const int ih = state.slide_image->height;
            int draw_w = avail_w;
            int draw_h = static_cast<int>(static_cast<int64_t>(draw_w) * ih / iw);
            if (draw_h > avail_h) {
                draw_h = avail_h;
                draw_w = static_cast<int>(static_cast<int64_t>(draw_h) * iw / ih);
            }
            const int image_x = content.x + std::max(0, (avail_w - draw_w) / 2);
            const int image_y = content.bottom() - draw_h;  // bottom-aligned -> 16px above controls
            DrawScaledPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width,
                                        portrait_height, {image_x, image_y, draw_w, draw_h},
                                        state.slide_image, design::color::kBlack);
        }
    }

    DrawCarousel(framebuffer, raw_width, raw_height, portrait_width, portrait_height, state.carousel,
                 style);
}

}  // namespace epaper_ui
