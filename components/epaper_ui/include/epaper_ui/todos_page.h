#ifndef EPAPER_UI_TODOS_PAGE_H_
#define EPAPER_UI_TODOS_PAGE_H_

#include <cstdint>
#include <string>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/notes_page.h"
#include "epaper_ui/status_bar.h"
#include "epaper_ui/timeline_list.h"

namespace epaper_ui {

// Black card at the top of the timeline while one or more todo alarms are due
// ("Call the bank about the card · due 14:00 · 30 min ago", or "2 alarms due · since 14:00").
struct TodosDueCardState {
    bool visible = false;
    bool focused = false;
    std::string title_text = {};
    std::string detail_text = {};

    bool operator==(const TodosDueCardState& other) const = default;
};

struct TodosPageState {
    int navigation_focus_index = -1;
    std::string title_text = "Todos";
    TodosDueCardState due_card = {};
    TimelineListState timeline = {};

    bool operator==(const TodosPageState& other) const = default;
};

// Todos and Notes share the timeline touch model; reuse its hit result type.
using TodosTimelineHit = NotesTimelineHit;

TodosTimelineHit HitTestTodosTimeline(int portrait_width,
                                      int portrait_height,
                                      const TodosPageState& state,
                                      int x,
                                      int y);

void DrawTodosPage(uint8_t* framebuffer,
                   int raw_width,
                   int raw_height,
                   int portrait_width,
                   int portrait_height,
                   const TodosPageState& state,
                   const StatusBarState& status_bar_state,
                   const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_TODOS_PAGE_H_
