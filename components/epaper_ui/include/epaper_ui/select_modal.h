#ifndef EPAPER_UI_SELECT_MODAL_H_
#define EPAPER_UI_SELECT_MODAL_H_

#include <string>
#include <vector>

#include "epaper_ui/overlay_geometry.h"

namespace epaper_ui {

struct SelectModalItemState {
    std::string label_text = {};
    // Only meaningful when the owning SelectModalState::multi_select is true. Renders a
    // checkmark (SelectItemState::checked already supports this) and is toggled in place by a
    // click rather than submitting the modal.
    bool checked = false;
    // Only meaningful when multi_select is true: a click on this item submits the modal (with
    // the current checked state of every item) instead of toggling. Ignored otherwise -- a
    // single-select modal always submits on click, exactly as before.
    bool is_submit = false;
};

struct SelectModalState {
    bool visible = false;
    std::string title_text = {};
    // Optional detail block under the title (e.g. a todo's full text + "Today 07:30 · alarm on"),
    // separated from the action list by a divider. Empty = old title-then-list layout.
    std::string body_text = {};
    std::string meta_text = {};
    int selected_index = 0;
    std::vector<SelectModalItemState> items = {};
    // When true, a click on a non-is_submit item toggles its `checked` flag and keeps the modal
    // open, instead of the normal single-select submit-and-close. Existing single-select callers
    // leave this false and see no behavior change.
    bool multi_select = false;
    // Grey note under the actions (design S97b/S97c topic popups); newlines break lines.
    std::string footnote_text = {};
    // When > 0 the panel's bottom edge sits here instead of the default top position.
    int bottom_y = 0;
    // When true (and bottom_y is 0) the panel sits vertically centred on the screen.
    bool centered = false;
    // Info popups: when > 0 the panel's top edge (default 96; Shopping S95i uses 120).
    int top_y = 0;
    // Long body (design S22c): more than two lines go into a scrolling text box above the
    // actions. While body_focused, Up/Down scroll it by a line (body_scroll) instead of moving
    // the selection, and no action row is highlighted.
    bool body_focused = false;
    int body_scroll = 0;
};

// True when the body is shown in the scrolling box (action popup, more than two lines).
bool SelectModalHasLongBody(const SelectModalState& state);
// Highest body_scroll (lines) for a long body; 0 otherwise.
int SelectModalBodyMaxScroll(const SelectModalState& state);

UiRect SelectModalPanelBounds(int portrait_width,
                              int portrait_height,
                              const SelectModalState& state);
UiRect SelectModalItemBounds(int portrait_width,
                             int portrait_height,
                             const SelectModalState& state,
                             int index);
int HitTestSelectModalItem(int portrait_width,
                           int portrait_height,
                           const SelectModalState& state,
                           int x,
                           int y,
                           bool* hit);
void DrawSelectModal(uint8_t* framebuffer,
                     int raw_width,
                     int raw_height,
                     int portrait_width,
                     int portrait_height,
                     const SelectModalState& state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SELECT_MODAL_H_
