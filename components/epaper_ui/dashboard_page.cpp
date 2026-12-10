#include "epaper_ui/dashboard_page.h"

#include <algorithm>
#include <array>

#include "drawn_icons.h"
#include "epaper_ui/menu_container.h"
#include "project_assets.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr int kMargin = design::spacing::k16;
constexpr int kContentTopGap = design::spacing::k32;
constexpr int kMiddleMenuGap = design::spacing::k8;
constexpr int kDashboardRowHeight = 64;
constexpr auto kProgressLabelRole = design::TypographyRole::kLabelSmallBlack;

constexpr std::array<const char*, kDashboardMenuItemCount> kMenuLabels = {
    "Follow up", "Todos", "Notes", "Shopping", "Reading",
};

int PageWidth(int portrait_width)
{
    return std::max(0, portrait_width - (2 * kMargin));
}

WelcomeMessageStyle WelcomeStyle(int width)
{
    WelcomeMessageStyle style = {};
    style.title_max_width = width;
    return style;
}

CompletionBannerStyle BannerStyle(int width)
{
    CompletionBannerStyle style = {};
    style.width = width;
    return style;
}

ProgressBarStyle ProgressStyle(int width)
{
    ProgressBarStyle style = {};
    style.label_role = kProgressLabelRole;
    // Design S10: 8 px bar (1 px border, 6 px fill) at y268, labels at y280.
    style.bar_height = 8;
    style.width = width;
    return style;
}

bool IsHidden(const DashboardPageState& state, int index)
{
    return (state.menu.hidden_mask & (1u << index)) != 0;
}

// Row position of slot `index` among the visible items, or -1 when hidden.
int VisualRow(const DashboardPageState& state, int index)
{
    if (IsHidden(state, index)) {
        return -1;
    }
    int row = 0;
    for (int i = 0; i < index; ++i) {
        row += IsHidden(state, i) ? 0 : 1;
    }
    return row;
}

int VisibleCount(const DashboardPageState& state)
{
    int count = 0;
    for (int i = 0; i < kDashboardMenuItemCount; ++i) {
        count += IsHidden(state, i) ? 0 : 1;
    }
    return count;
}

MenuContainerState MenuState(const DashboardPageState& state)
{
    return {state.menu.selected_index, VisibleCount(state)};
}

MenuContainerStyle MenuStyle(int width, const DashboardPageState& state)
{
    MenuContainerStyle style = {};
    style.direction = MenuContainerDirection::kVertical;
    style.sizing = MenuContainerSizing::kFixedItemExtent;
    style.width = width;
    // Design S10: 64 px rows (316..636) so the due-alarm card at y646 never covers Reading.
    // First run (hint card instead of the progress bar, design S11): 60 px rows from y350.
    style.item_height = state.shows_completion_banner ? 60 : kDashboardRowHeight;
    style.item_gap = 0;
    return style;
}

struct Layout {
    UiRect welcome = {};
    bool shows_banner = false;
    UiRect middle = {};
    int menu_y = 0;
};

Layout BuildLayout(int portrait_width, int portrait_height, const DashboardPageState& state)
{
    (void)portrait_height;
    const int page_width = PageWidth(portrait_width);
    const int content_top = StatusBarHeight() + kContentTopGap;

    Layout layout = {};
    layout.welcome =
        WelcomeMessageBounds(kMargin, content_top, state.welcome_message, WelcomeStyle(page_width));
    // Design S10/S11: the bar / hint card sits at y268 whatever the headline length.
    const int middle_y = std::max(268, layout.welcome.bottom() + design::spacing::k16);
    layout.shows_banner = state.shows_completion_banner;
    if (layout.shows_banner) {
        layout.middle = CompletionBannerBounds(kMargin, middle_y, state.completion_banner,
                                               BannerStyle(page_width));
    } else {
        layout.middle =
            ProgressBarBounds(kMargin, middle_y, state.current_progress, ProgressStyle(page_width));
    }
    // Rows start 48 px below the bar (y316) or 8 px below the hint card (y350).
    layout.menu_y = layout.shows_banner ? layout.middle.bottom() + kMiddleMenuGap : middle_y + 48;
    return layout;
}

bool MenuItemShowsBadge(const DashboardPageMenuState& menu, int index)
{
    switch (index) {
        case 0:
            return menu.shows_follow_up_badge;
        case 1:
            return menu.shows_todos_badge;
        case 2:
            return menu.shows_notes_badge;
        case 3:
            return menu.shows_shopping_badge;
        case 4:
            return menu.shows_reading_badge;
        default:
            return false;
    }
}

BadgeState MenuItemBadge(const DashboardPageMenuState& menu, int index)
{
    switch (index) {
        case 0:
            return {menu.follow_up_badge_text, false};
        case 1:
            return {menu.todos_badge_text, false};
        case 2:
            return {menu.notes_badge_text, false};
        case 3:
            return {menu.shopping_badge_text, false};
        case 4:
            return {menu.reading_badge_text, false};
        default:
            return {};
    }
}

// Design S91: 448x64 black card at y646 with an 8 px grey drop shadow, bell icon tile on the left,
// small meta line + bold title in white.
void DrawDueBanner(uint8_t* fb, int rw, int rh, int pw, int ph, const DashboardDueBannerState& banner)
{
    if (!banner.visible) {
        return;
    }
    constexpr int kBannerY = 646;
    constexpr int kBannerHeight = 64;
    constexpr int kShadow = 8;
    const int width = PageWidth(pw);
    FillPortraitRect(fb, rw, rh, pw, ph, {kMargin + kShadow, kBannerY + kShadow, width, kBannerHeight},
                     design::color::kGrayLight);
    FillPortraitRect(fb, rw, rh, pw, ph, {kMargin, kBannerY, width, kBannerHeight},
                     design::color::kBlack);
    DrawPortraitMonoAsset(fb, rw, rh, pw, ph, kMargin + 14, kBannerY + 14,
                          drawn_icons::Get(DrawnIconId::kBell), design::color::kWhite);
    constexpr int kTextX = kMargin + 60;
    const int text_width = width - 60 - 12;
    // Design S91: meta 16/600 at +6, title 21/700 at +27.
    DrawTypographyText(fb, rw, rh, pw, ph, kTextX, kBannerY + 6,
                       FitLabelText(design::TypographyRole::kText16, banner.meta_text, text_width),
                       design::TypographyRole::kText16, design::color::kWhite);
    DrawTypographyText(fb, rw, rh, pw, ph, kTextX, kBannerY + 27,
                       FitLabelText(design::TypographyRole::kText21Bold, banner.title_text,
                                    text_width),
                       design::TypographyRole::kText21Bold, design::color::kWhite);
}

}  // namespace

const char* DashboardMenuItemLabel(int index)
{
    if (index < 0 || index >= kDashboardMenuItemCount) {
        return "";
    }
    return kMenuLabels[static_cast<size_t>(index)];
}

UiRect DashboardMenuItemBounds(int portrait_width,
                               int portrait_height,
                               const DashboardPageState& state,
                               int index)
{
    if (index < 0 || index >= kDashboardMenuItemCount || IsHidden(state, index)) {
        return {};
    }
    const Layout layout = BuildLayout(portrait_width, portrait_height, state);
    return MenuContainerItemBounds(kMargin, layout.menu_y, MenuState(state),
                                   MenuStyle(PageWidth(portrait_width), state), VisualRow(state, index));
}

bool HitTestDashboardMenuItem(int portrait_width,
                              int portrait_height,
                              const DashboardPageState& state,
                              int x,
                              int y,
                              int* index)
{
    if (index != nullptr) {
        *index = -1;
    }
    for (int candidate = 0; candidate < kDashboardMenuItemCount; ++candidate) {
        const UiRect bounds =
            DashboardMenuItemBounds(portrait_width, portrait_height, state, candidate);
        if (!bounds.IsEmpty() && bounds.Contains(x, y)) {
            if (index != nullptr) {
                *index = candidate;
            }
            return true;
        }
    }
    return false;
}

void DrawDashboardPage(uint8_t* framebuffer,
                       int raw_width,
                       int raw_height,
                       int portrait_width,
                       int portrait_height,
                       const DashboardPageState& state,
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

    const int page_width = PageWidth(portrait_width);
    const Layout layout = BuildLayout(portrait_width, portrait_height, state);

    DrawWelcomeMessage(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       layout.welcome.x, layout.welcome.y, state.welcome_message,
                       WelcomeStyle(page_width));

    if (layout.shows_banner) {
        DrawCompletionBanner(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                             layout.middle.x, layout.middle.y, state.completion_banner,
                             BannerStyle(page_width));
    } else {
        DrawProgressBar(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                        layout.middle.x, layout.middle.y, state.current_progress,
                        ProgressStyle(page_width));
    }

    const int visible_count = VisibleCount(state);
    for (int index = 0; index < kDashboardMenuItemCount; ++index) {
        const int row = VisualRow(state, index);
        if (row < 0) {
            continue;
        }
        const UiRect bounds = MenuContainerItemBounds(kMargin, layout.menu_y, MenuState(state),
                                                      MenuStyle(page_width, state), row);
        MenuItemState item = {};
        item.label_text = DashboardMenuItemLabel(index);
        item.selected = index == state.menu.selected_index;
        item.shows_badge = MenuItemShowsBadge(state.menu, index);
        item.badge = MenuItemBadge(state.menu, index);
        item.shows_bell = index == 1 && state.menu.todos_alarm && item.shows_badge;

        MenuItemStyle item_style = {};
        item_style.width = bounds.width;
        item_style.height = bounds.height;
        if (row == visible_count - 1) {
            item_style.bottom_border_thickness = 0;  // no separator under the last row
        }
        DrawMenuItem(framebuffer, raw_width, raw_height, portrait_width, portrait_height, bounds.x,
                     bounds.y, item, item_style);
    }

    DrawDueBanner(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                  state.due_banner);

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
