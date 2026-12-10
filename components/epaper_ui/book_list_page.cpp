#include "epaper_ui/book_list_page.h"

#include <algorithm>
#include <string>
#include <vector>

#include "project_assets.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr auto kTitleRole = design::TypographyRole::kHeadingH1;
constexpr int kSideInset = design::spacing::k16;
constexpr int kTopGap = design::spacing::k24;
constexpr int kHeadingBottomPadding = design::spacing::k24;
constexpr int kListFooterGap = design::spacing::k16;

int FooterTop(int portrait_height)
{
    return portrait_height - design::global_footer::kBottomPadding -
           design::global_footer::kButtonSize;
}

SelectListStyle ListStyle(int width, int panel_height)
{
    SelectListStyle style = {};
    style.width = width;
    style.panel_height = panel_height;
    return style;
}

struct Layout {
    UiRect books_list = {};
};

Layout BuildLayout(int portrait_width, int portrait_height)
{
    const int page_x = kSideInset;
    const int page_width = std::max(0, portrait_width - (2 * kSideInset));
    const int title_y = StatusBarHeight() + kTopGap;
    const int title_bottom = title_y + LineHeight(kTitleRole);
    const int list_y = title_bottom + kHeadingBottomPadding;
    const int footer_top = FooterTop(portrait_height);
    const int panel_height = std::max(0, footer_top - kListFooterGap - list_y);

    return {.books_list = SelectListPanelBounds(page_x, list_y, ListStyle(page_width, panel_height))};
}

// Design S53 "Books - empty": framed card with a USB icon and the four OTG steps.
struct Segment {
    const char* text;
    bool bold;
};

void DrawBooksEmpty(uint8_t* fb, int rw, int rh, int pw, int ph, bool server_connected)
{
    const auto text = [&](int x, int y, const std::string& value, design::TypographyRole role,
                          uint8_t tone) {
        DrawTypographyText(fb, rw, rh, pw, ph, x, y, value, role, tone);
    };
    const auto centred = [&](int y, const std::string& value, design::TypographyRole role,
                             uint8_t tone) {
        text(16 + (448 - MeasureText(role, value)) / 2, y, value, role, tone);
    };
    const UiRect frame = {16, 139, 448, 513};
    DrawRoundedPortraitBorder(fb, rw, rh, pw, ph, frame, design::layout::kCornerRadius, 2,
                              design::color::kBlack);
    const EmbeddedImageAsset* usb = project_assets::GetIcon(EmbeddedIconId::kUsbStorage);
    if (usb != nullptr) {
        DrawScaledPortraitMonoAsset(fb, rw, rh, pw, ph, {218, 172, 44, 44}, usb,
                                    design::color::kBlack);
    }
    centred(228, "No books yet", design::TypographyRole::kLabelMediumBold, design::color::kBlack);
    centred(266, "Add books from a computer:", design::TypographyRole::kText21,
            design::color::kBlack);
    FillPortraitRect(fb, rw, rh, pw, ph, {40, 310, 400, 1}, design::color::kBlack);

    // Arrows use the font's arrow glyph (NormalizeText); bold parts as in the design.
    static const std::vector<std::vector<Segment>> kSteps[] = {
        {{{"Settings \xE2\x86\x92 Storage \xE2\x86\x92 ", false}, {"Enable OTG", true}}},
        {{{"Connect to a computer via USB-C", false}}},
        {{{"Copy ", false}, {".txt", true}, {" files into the ", false}, {"books", true}},
         {{"folder on the SD card", false}}},
        {{{"Eject the drive, then ", false}, {"Disable OTG", true}},
         {{"mode", true}}},
    };
    static constexpr int kStepTop[] = {334, 396, 458, 544};
    for (int i = 0; i < 4; ++i) {
        const int top = kStepTop[i];
        FillRoundedPortraitRect(fb, rw, rh, pw, ph, {40, top, 32, 32},
                                design::layout::kCornerRadius, design::color::kBlack);
        const std::string number = std::to_string(i + 1);
        text(40 + (32 - MeasureText(design::TypographyRole::kText21Bold, number)) / 2, top + 3,
             number, design::TypographyRole::kText21Bold, design::color::kWhite);
        int y = top + 2;
        for (const std::vector<Segment>& line : kSteps[i]) {
            int x = 86;
            for (const Segment& segment : line) {
                // 21 px: the small fonts carry the arrow glyph (design 22 px).
                const auto role = segment.bold ? design::TypographyRole::kText21Bold
                                               : design::TypographyRole::kText21;
                text(x, y, segment.text, role, design::color::kBlack);
                x += MeasureText(role, segment.text);
            }
            y += 28;
        }
    }
    centred(614, "Only .txt files \xC2\xB7 folders are OK", design::TypographyRole::kText18,
            design::color::kTextSecondary);

    // Dashed hint under the frame: web upload with a server; greyed in Gemini mode.
    const uint8_t hint_tone = server_connected ? design::color::kBlack : design::color::kTextSecondary;
    const UiRect hint = {16, 667, 448, 44};
    constexpr int kDash = 6;
    for (int x = hint.x; x < hint.right(); x += 2 * kDash) {
        const int w = std::min(kDash, hint.right() - x);
        FillPortraitRect(fb, rw, rh, pw, ph, {x, hint.y, w, 2}, hint_tone);
        FillPortraitRect(fb, rw, rh, pw, ph, {x, hint.bottom() - 2, w, 2}, hint_tone);
    }
    for (int y = hint.y; y < hint.bottom(); y += 2 * kDash) {
        const int h = std::min(kDash, hint.bottom() - y);
        FillPortraitRect(fb, rw, rh, pw, ph, {hint.x, y, 2, h}, hint_tone);
        FillPortraitRect(fb, rw, rh, pw, ph, {hint.right() - 2, y, 2, h}, hint_tone);
    }
    centred(677,
            server_connected ? "Or upload on fenlog.narru.dev > Books"
                             : "Or upload from the internet with server",
            design::TypographyRole::kText18Bold, hint_tone);
}

}  // namespace

UiRect BookListListBounds(int portrait_width, int portrait_height, const BookListPageState&)
{
    return BuildLayout(portrait_width, portrait_height).books_list;
}

void DrawBookListPage(uint8_t* framebuffer,
                      int raw_width,
                      int raw_height,
                      int portrait_width,
                      int portrait_height,
                      const BookListPageState& state,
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

    const Layout layout = BuildLayout(portrait_width, portrait_height);
    const int title_x = kSideInset;
    const int title_y = StatusBarHeight() + kTopGap;
    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       title_x, title_y, state.title_text, kTitleRole, design::color::kBlack);

    if (state.show_empty) {
        DrawBooksEmpty(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       state.server_connected);
    } else {
        DrawSelectList(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       layout.books_list.x, layout.books_list.y, state.books_list,
                       ListStyle(layout.books_list.width, layout.books_list.height));
    }

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
