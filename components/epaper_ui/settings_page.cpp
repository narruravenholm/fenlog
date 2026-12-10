#include "epaper_ui/settings_page.h"

#include <array>

#include "epaper_ui/settings_card_list.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr auto kTitleRole = design::TypographyRole::kHeadingH1;

constexpr std::array<const char*, kSettingsMenuItemCount> kSettingsMenuLabels = {
    "Network", "Time", "Storage", "Sounds", "Sync", "Topics", "Features", "About", "Manual",
};

SettingsCardRow Row(int index, std::string value)
{
    SettingsCardRow row = {};
    row.label = kSettingsMenuLabels[static_cast<size_t>(index)];
    row.value = std::move(value);
    return row;
}

}  // namespace

const char* SettingsMenuItemLabel(int index)
{
    if (index < 0 || index >= kSettingsMenuItemCount) {
        return "";
    }
    return kSettingsMenuLabels[static_cast<size_t>(index)];
}

void DrawSettingsPage(uint8_t* framebuffer,
                      int raw_width,
                      int raw_height,
                      int portrait_width,
                      int portrait_height,
                      const SettingsPageState& state,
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
    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                       design::layout::kSideMargin, StatusBarHeight() + design::spacing::k16,
                       state.title_text, kTitleRole, design::color::kBlack);

    const SettingsPageMenuState& m = state.menu;
    SettingsCardListState list = {};
    list.selected_index = m.selected_index;
    SettingsCardRow sounds = Row(3, m.sounds_on ? "On" : "Off");
    sounds.accessory = SettingsCardAccessory::kToggle;
    sounds.toggle_on = m.sounds_on;
    SettingsCardRow sync = Row(4, m.sync_value);
    sync.disabled = m.sync_disabled;
    list.sections.push_back({.title = "Device", .rows =
                             {Row(0, m.network_value), Row(1, m.time_value),
                              Row(2, m.storage_value), sounds, sync}});
    list.sections.push_back({.title = "Content", .rows = {Row(5, m.topics_value), Row(6, "")}});
    list.sections.push_back({.title = "Help", .rows = {Row(7, m.about_value), Row(8, "")}});
    // Design S60: first section label at y 120, content cut at 712 (the HELP card ends at 716).
    DrawSettingsCardList(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                         StatusBarHeight() + 76, design::layout::kContentCutY + 8, list);

    DrawGlobalFooter(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                     footer_state);
}

}  // namespace epaper_ui
