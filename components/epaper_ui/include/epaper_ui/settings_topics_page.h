#ifndef EPAPER_UI_SETTINGS_TOPICS_PAGE_H_
#define EPAPER_UI_SETTINGS_TOPICS_PAGE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "epaper_ui/global_footer.h"
#include "epaper_ui/settings_card_list.h"
#include "epaper_ui/status_bar.h"

namespace epaper_ui {

// Design S67 "Topics" (hub: one row per section) and S96/S97 "<Section> topics" (the topics of
// one section: a "USED BY THE AI" card, "SUGGESTED BY THE AI" dashed rows, "+ Add by voice").
struct SettingsTopicsSuggestedRow {
    std::string label = {};
    std::string value = {};

    bool operator==(const SettingsTopicsSuggestedRow& other) const = default;
};

struct SettingsTopicsPageState {
    int navigation_focus_index = -1;
    std::string title_text = "Topics";
    // Hub: `list` holds the "PER SECTION" card and `note_text` the grey note below it.
    // Section page: `list` holds the "USED BY THE AI" card, `suggested` the dashed rows.
    bool hub = true;
    SettingsCardListState list = {};
    std::string note_text = {};
    std::vector<SettingsTopicsSuggestedRow> suggested = {};
    // Focus over suggested rows (index into `suggested`), -1 = none.
    int selected_suggested = -1;
    bool add_selected = false;

    bool operator==(const SettingsTopicsPageState& other) const = default;
};

void DrawSettingsTopicsPage(uint8_t* framebuffer,
                            int raw_width,
                            int raw_height,
                            int portrait_width,
                            int portrait_height,
                            const SettingsTopicsPageState& state,
                            const StatusBarState& status_bar_state,
                            const GlobalFooterState& footer_state);

}  // namespace epaper_ui

#endif  // EPAPER_UI_SETTINGS_TOPICS_PAGE_H_
