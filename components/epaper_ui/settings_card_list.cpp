#include "epaper_ui/settings_card_list.h"

#include <algorithm>

#include "asset_manifest.h"
#include "design_tokens.h"
#include "drawn_icons.h"
#include "project_assets.h"
#include "render_utils.h"

namespace epaper_ui {
namespace {

constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kWhite = design::color::kWhite;
constexpr uint8_t kGrey = design::color::kSurfaceRaised;
constexpr uint8_t kGreyText = design::color::kTextSecondary;

constexpr int kMargin = 16;
constexpr int kCardWidth = 448;
constexpr int kLabelHeight = 22;   // section label 14/18 + 4
constexpr int kCardPadding = 4;    // focus fill inset inside the 2 px border
constexpr int kSectionGap = 10;    // card bottom -> next section label
constexpr auto kSectionRole = design::TypographyRole::kText14Bold;
constexpr auto kLabelRole = design::TypographyRole::kText21Bold;
constexpr auto kValueRole = design::TypographyRole::kText16;

int SectionHeight(const SettingsCardSection& section)
{
    const int label = section.title.empty() ? 0 : kLabelHeight;
    return label + (static_cast<int>(section.rows.size()) * kSettingsCardRowHeight) +
           (2 * kCardPadding);
}

std::string Upper(std::string text)
{
    for (char& ch : text) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return text;
}

}  // namespace

int SettingsCardListRowCount(const SettingsCardListState& state)
{
    int count = 0;
    for (const SettingsCardSection& section : state.sections) {
        count += static_cast<int>(section.rows.size());
    }
    return count;
}

void DrawSettingsToggle(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        int x,
                        int y,
                        bool on,
                        bool inverted)
{
    const UiRect pill = {x, y, 60, 30};
    const uint8_t ink = inverted ? kWhite : kBlack;
    const uint8_t paper = inverted ? kBlack : kWhite;
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            pill, 15, on ? ink : paper);
    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              pill, 15, 2, ink);
    const UiRect knob = {on ? x + 34 : x + 4, y + 4, 22, 22};
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            knob, 11, on ? paper : ink);
}

int DrawSettingsCardList(uint8_t* framebuffer,
                         int raw_width,
                         int raw_height,
                         int portrait_width,
                         int portrait_height,
                         int origin_y,
                         int clip_bottom,
                         const SettingsCardListState& state)
{
    if (framebuffer == nullptr) {
        return origin_y;
    }

    // Scroll by whole sections: skip leading sections until the selected row's section fits.
    size_t first_section = 0;
    {
        int flat = 0;
        int selected_section = -1;
        for (size_t s = 0; s < state.sections.size(); ++s) {
            const int rows = static_cast<int>(state.sections[s].rows.size());
            if (state.selected_index >= flat && state.selected_index < flat + rows) {
                selected_section = static_cast<int>(s);
            }
            flat += rows;
        }
        if (selected_section >= 0) {
            while (first_section < static_cast<size_t>(selected_section)) {
                int bottom = origin_y;
                for (size_t s = first_section; s <= static_cast<size_t>(selected_section); ++s) {
                    bottom += SectionHeight(state.sections[s]) + kSectionGap;
                }
                if (bottom - kSectionGap <= clip_bottom) {
                    break;
                }
                ++first_section;
            }
        }
    }

    int flat = 0;
    for (size_t s = 0; s < first_section; ++s) {
        flat += static_cast<int>(state.sections[s].rows.size());
    }

    int y = origin_y;
    int last_bottom = origin_y;
    for (size_t s = first_section; s < state.sections.size(); ++s) {
        const SettingsCardSection& section = state.sections[s];
        if (y + SectionHeight(section) > clip_bottom) {
            break;
        }
        if (!section.title.empty()) {
            DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                               portrait_height, kMargin + 4, y, Upper(section.title), kSectionRole,
                               kGreyText);
            y += kLabelHeight;
        }
        const int rows = static_cast<int>(section.rows.size());
        const UiRect card = {kMargin, y, kCardWidth,
                             (rows * kSettingsCardRowHeight) + (2 * kCardPadding)};
        DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, card, design::layout::kCornerRadius, 2, kBlack);

        for (int r = 0; r < rows; ++r) {
            const SettingsCardRow& row = section.rows[static_cast<size_t>(r)];
            const int row_y = card.y + kCardPadding + (r * kSettingsCardRowHeight);
            const bool selected = flat + r == state.selected_index;
            const bool next_selected = flat + r + 1 == state.selected_index;
            if (selected) {
                FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                        portrait_height,
                                        {card.x + kCardPadding, row_y, card.width - 8,
                                         kSettingsCardRowHeight},
                                        design::layout::kCornerRadius, kBlack);
            } else if (r + 1 < rows && !next_selected) {
                FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                 portrait_height,
                                 {card.x + 16, row_y + kSettingsCardRowHeight, card.width - 32, 1},
                                 kGrey);
            }
            const uint8_t label_tone = selected ? kWhite : (row.disabled ? kGreyText : kBlack);
            const uint8_t value_tone = selected ? kWhite : kGreyText;
            DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                               portrait_height, card.x + 20, row_y + 14,
                               FitLabelText(kLabelRole, row.label, 220), kLabelRole, label_tone);
            int right = card.right() - 20;
            if (row.accessory == SettingsCardAccessory::kToggle) {
                right -= 60;
                DrawSettingsToggle(framebuffer, raw_width, raw_height, portrait_width,
                                   portrait_height, right, row_y + 12, row.toggle_on, selected);
                right -= 14;
            } else if (row.accessory == SettingsCardAccessory::kChevron) {
                right -= 28;
                const EmbeddedImageAsset* chevron =
                    project_assets::GetIcon(EmbeddedIconId::kChevronRight);
                DrawScaledPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width,
                                            portrait_height, {right, row_y + 13, 28, 28}, chevron,
                                            selected ? kWhite : kBlack);
                right -= 10;
            }
            if (!row.value.empty()) {
                const std::string value =
                    FitLabelText(kValueRole, row.value, std::max(0, right - (card.x + 200)));
                const int w = MeasureText(kValueRole, value);
                DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                                   portrait_height, right - w, row_y + 17, value, kValueRole,
                                   value_tone);
            }
        }
        flat += rows;
        last_bottom = card.bottom();
        y = card.bottom() + kSectionGap;
    }
    (void)drawn_icons::Get;
    return last_bottom;
}

}  // namespace epaper_ui
