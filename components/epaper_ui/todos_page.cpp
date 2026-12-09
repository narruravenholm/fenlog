#include "epaper_ui/todos_page.h"

#include <algorithm>

#include "drawn_icons.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr int kMargin = design::spacing::k16;
constexpr int kContentTopGap = design::spacing::k16;
constexpr int kHeadingTimelineGap = design::spacing::k16;
constexpr int kDueCardHeight = 80;
constexpr int kDueCardGap = design::spacing::k16;
constexpr int kDueCardPadding = design::spacing::k16;
constexpr int kDueIconSize = 36;
constexpr auto kDueTitleRole = design::TypographyRole::kLabelMediumBold;
constexpr auto kDueDetailRole = design::TypographyRole::kLabelSmall;
constexpr int kTimelineFooterGap = design::spacing::k16;
constexpr auto kHeadingRole = design::TypographyRole::kHeadingH1;

int PageWidth(int portrait_width)
{
    return std::max(0, portrait_width - (2 * kMargin));
}

int FooterTop(int portrait_height)
{
    return portrait_height - design::global_footer::kBottomPadding -
           design::global_footer::kButtonSize;
}

struct Layout {
    UiRect heading = {};
    UiRect due_card = {};
    UiRect timeline = {};
};

Layout BuildLayout(int portrait_width, int portrait_height, const TodosPageState& state)
{
    const int page_width = PageWidth(portrait_width);
    const int content_top = StatusBarHeight() + kContentTopGap;

    Layout layout = {};
    layout.heading = {kMargin, content_top, page_width, LineHeight(kHeadingRole)};

    int timeline_top = layout.heading.bottom() + kHeadingTimelineGap;
    if (state.due_card.visible) {
        layout.due_card = {kMargin, timeline_top, page_width, kDueCardHeight};
        timeline_top = layout.due_card.bottom() + kDueCardGap;
    }
    const int footer_top = FooterTop(portrait_height);
    const int timeline_height = std::max(0, footer_top - kTimelineFooterGap - timeline_top);
    layout.timeline = {kMargin, timeline_top, page_width, timeline_height};
    return layout;
}

TimelineListStyle TimelineStyle(const UiRect& timeline)
{
    TimelineListStyle style = {};
    style.width = timeline.width;
    style.height = timeline.height;
    return style;
}

}  // namespace

TodosTimelineHit HitTestTodosTimeline(int portrait_width,
                                      int portrait_height,
                                      const TodosPageState& state,
                                      int x,
                                      int y)
{
    const Layout layout = BuildLayout(portrait_width, portrait_height, state);
    if (layout.timeline.IsEmpty() || !layout.timeline.Contains(x, y)) {
        return {};
    }
    const TimelineLayout timeline_layout =
        BuildTimelineLayout(portrait_width, portrait_height, layout.timeline.x, layout.timeline.y,
                            state.timeline, TimelineStyle(layout.timeline));
    for (const TimelineGroupHit& group : timeline_layout.groups) {
        for (const TimelineItemHit& item : group.items) {
            if (!item.bounds.IsEmpty() && item.bounds.Contains(x, y)) {
                return {NotesTimelineHitKind::kItem, group.group_index, item.item_index};
            }
        }
    }
    for (const TimelineGroupHit& group : timeline_layout.groups) {
        if (!group.chip_bounds.IsEmpty() && group.chip_bounds.Contains(x, y)) {
            return {NotesTimelineHitKind::kGroupChip, group.group_index, -1};
        }
    }
    return {};
}

void DrawTodosPage(uint8_t* framebuffer,
                   int raw_width,
                   int raw_height,
                   int portrait_width,
                   int portrait_height,
                   const TodosPageState& state,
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

    const Layout layout = BuildLayout(portrait_width, portrait_height, state);

    if (!state.title_text.empty()) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           layout.heading.x, layout.heading.y, state.title_text, kHeadingRole,
                           design::color::kBlack);
    }

    if (state.due_card.visible && !layout.due_card.IsEmpty()) {
        const UiRect& card = layout.due_card;
        // Black card; a focused card gets a white inner ring so the selection still reads.
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                portrait_height, card, design::spacing::k4, design::color::kBlack);
        if (state.due_card.focused) {
            DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                      portrait_height,
                                      {card.x + 4, card.y + 4, card.width - 8, card.height - 8},
                                      design::spacing::k4, 2, design::color::kWhite);
        }
        const int icon_x = card.x + kDueCardPadding;
        const int icon_y = card.y + (card.height - kDueIconSize) / 2;
        DrawPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              icon_x, icon_y, drawn_icons::Get(DrawnIconId::kBell),
                              design::color::kWhite);
        const int text_x = icon_x + kDueIconSize + kDueCardPadding;
        const int text_width = std::max(0, card.right() - kDueCardPadding - text_x);
        const int text_block = LineHeight(kDueTitleRole) + LineHeight(kDueDetailRole);
        const int text_y = card.y + (card.height - text_block) / 2;
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           text_x, text_y,
                           FitLabelText(kDueTitleRole, state.due_card.title_text, text_width),
                           kDueTitleRole, design::color::kWhite);
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                           text_x, text_y + LineHeight(kDueTitleRole),
                           FitLabelText(kDueDetailRole, state.due_card.detail_text, text_width),
                           kDueDetailRole, design::color::kWhite);
    }

    DrawTimelineList(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     layout.timeline.x, layout.timeline.y, state.timeline,
                     TimelineStyle(layout.timeline));

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
