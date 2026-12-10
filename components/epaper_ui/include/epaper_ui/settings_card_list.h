#ifndef EPAPER_UI_SETTINGS_CARD_LIST_H_
#define EPAPER_UI_SETTINGS_CARD_LIST_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/overlay_geometry.h"

namespace epaper_ui {

// Design master "Lists & cards" (boards S60 Settings, S61 Network, S63 Time, S69 Features, S80
// Sync): a grey caps section label over a bordered card of 54 px rows. A row has a Row-label
// (21/700), an optional grey value right-aligned (16/600), an optional sub line (16/600, 70 px
// row), and optionally an inline toggle or a chevron. The focused row is filled black; a disabled
// row is drawn grey. A section can instead be a grey 52 px button or a custom block the page draws
// itself, and can carry a grey note (17/600) under it.
enum class SettingsCardAccessory : uint8_t {
    kNone = 0,
    kToggle,
    kChevron,
};

struct SettingsCardRow {
    std::string label = {};
    std::string value = {};
    std::string sublabel = {};  // second grey line; makes the row 70 px high
    SettingsCardAccessory accessory = SettingsCardAccessory::kNone;
    bool toggle_on = false;
    bool disabled = false;
    bool strike = false;  // label struck through (topic "pending delete")

    bool operator==(const SettingsCardRow& other) const = default;
};

enum class SettingsCardSectionKind : uint8_t {
    kCard = 0,  // bordered card of rows (each row is one focus position)
    kButton,    // grey 52 px button with a 2 px border (one focus position)
    kCustom,    // page-drawn block of custom_height (focus positions: custom_focus_count)
};

struct SettingsCardSection {
    std::string title = {};  // drawn upper-case; empty = no label
    SettingsCardSectionKind kind = SettingsCardSectionKind::kCard;
    std::vector<SettingsCardRow> rows = {};
    std::string button_label = {};
    int custom_height = 0;
    bool custom_border = true;  // custom block drawn as a bordered card
    int custom_focus_count = 0;
    std::string note = {};  // grey note under the block; '\n' breaks lines
    int gap_before = -1;    // space above the label; -1 = the list's section_gap
    bool disabled = false;  // kButton: white with a grey border and label (needs a server)

    bool operator==(const SettingsCardSection& other) const = default;
};

struct SettingsCardListState {
    std::vector<SettingsCardSection> sections = {};
    int selected_index = -1;  // flat focus index over all sections; -1 = none
    // Card -> next section label. S60 uses 10, the newer boards (S61/S63/S69/S80) 20.
    int section_gap = 10;
    // 46x26 toggles (S61/S63/S69/S80) instead of the 60x30 ones of S60.
    bool compact_toggles = false;
    // Draws the 4 px scrollbar at x470 when the content is taller than the viewport.
    bool scrollbar = false;

    bool operator==(const SettingsCardListState& other) const = default;
};

inline constexpr int kSettingsCardRowHeight = 54;

// Total focus positions (rows + buttons + custom focus counts).
int SettingsCardListRowCount(const SettingsCardListState& state);

// Placement of each section after scrolling: `block` is the card / button / custom rect (the label
// sits 22 px above it), `first_focus` its first flat focus index.
struct SettingsCardBlockPlacement {
    UiRect block = {};
    int first_focus = 0;
};

// Scroll offset (px) that keeps the selected position (and the last section's note) in
// [origin_y, clip_bottom).
int SettingsCardListScroll(int origin_y, int clip_bottom, const SettingsCardListState& state);
std::vector<SettingsCardBlockPlacement> SettingsCardListPlacements(
    int origin_y, int clip_bottom, const SettingsCardListState& state);

// Draws the list from origin_y (the first section label's top), clipped to
// [origin_y, clip_bottom); scrolls so the selected position stays visible. Returns the bottom of
// the last block's note (after scrolling, unclipped). Custom blocks get only their border.
int DrawSettingsCardList(uint8_t* framebuffer,
                         int raw_width,
                         int raw_height,
                         int portrait_width,
                         int portrait_height,
                         int origin_y,
                         int clip_bottom,
                         const SettingsCardListState& state);

// Inline toggle. Classic 60x30 pill with a 22 knob, or compact 46x26 with an 18 knob.
// `inverted` = drawn on a black (focused) row; `disabled` = grey.
void DrawSettingsToggle(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        int x,
                        int y,
                        bool on,
                        bool inverted,
                        bool compact = false,
                        bool disabled = false);

// The 4 px scrollbar (track #BFBFBF, black thumb) used by scrolled settings pages.
void DrawSettingsScrollbar(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const UiRect& track,
                           int content_height,
                           int scroll);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_CARD_LIST_H_
