#ifndef EPAPER_UI_SETTINGS_CARD_LIST_H_
#define EPAPER_UI_SETTINGS_CARD_LIST_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/overlay_geometry.h"

namespace epaper_ui {

// Design master "Lists & cards" (boards S60 Settings, S63 Time, S69 Features, S80 Sync): a grey
// caps section label over a bordered card of 54 px rows. A row has a Row-label (21/700), an
// optional grey value right-aligned (16/600), and optionally an inline toggle or a chevron. The
// focused row is filled black; a disabled row is drawn grey.
enum class SettingsCardAccessory : uint8_t {
    kNone = 0,
    kToggle,
    kChevron,
};

struct SettingsCardRow {
    std::string label = {};
    std::string value = {};
    SettingsCardAccessory accessory = SettingsCardAccessory::kNone;
    bool toggle_on = false;
    bool disabled = false;

    bool operator==(const SettingsCardRow& other) const = default;
};

struct SettingsCardSection {
    std::string title = {};  // drawn upper-case; empty = no label
    std::vector<SettingsCardRow> rows = {};

    bool operator==(const SettingsCardSection& other) const = default;
};

struct SettingsCardListState {
    std::vector<SettingsCardSection> sections = {};
    int selected_index = -1;  // flat row index over all sections; -1 = none

    bool operator==(const SettingsCardListState& other) const = default;
};

inline constexpr int kSettingsCardRowHeight = 54;

int SettingsCardListRowCount(const SettingsCardListState& state);

// Draws the list from origin_y (the first section label's top), clipped at clip_bottom; scrolls by
// whole sections so the selected row stays visible. Returns the bottom of the last drawn card.
int DrawSettingsCardList(uint8_t* framebuffer,
                         int raw_width,
                         int raw_height,
                         int portrait_width,
                         int portrait_height,
                         int origin_y,
                         int clip_bottom,
                         const SettingsCardListState& state);

// Inline toggle (60x30 pill, 22 knob). `inverted` = drawn on a black (focused) row.
void DrawSettingsToggle(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        int x,
                        int y,
                        bool on,
                        bool inverted);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_CARD_LIST_H_
