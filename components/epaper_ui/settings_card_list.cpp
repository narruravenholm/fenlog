#include "epaper_ui/settings_card_list.h"

#include <algorithm>

#include "asset_manifest.h"
#include "design_tokens.h"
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
constexpr int kLabelHeight = 22;  // section label 14/18 + 4
constexpr int kCardPadding = 4;   // focus fill inset inside the 2 px border
constexpr int kSubRowHeight = 70;
constexpr int kButtonHeight = 52;
constexpr int kNotePitch = 26;      // layout: next label = note top + 26 per line + 22
constexpr int kNoteLinePitch = 23;  // drawn line spacing (17/600 at 1.35)
constexpr auto kSectionRole = design::TypographyRole::kText14Bold;
constexpr auto kLabelRole = design::TypographyRole::kText21Bold;
constexpr auto kValueRole = design::TypographyRole::kText16;
constexpr auto kNoteRole = design::TypographyRole::kText17;
constexpr auto kButtonRole = design::TypographyRole::kLabelSmall;

std::string Upper(std::string text)
{
    for (char& ch : text) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return text;
}

std::vector<std::string> NoteLines(const std::string& note)
{
    std::vector<std::string> lines;
    if (note.empty()) {
        return lines;
    }
    size_t start = 0;
    while (true) {
        const size_t end = note.find('\n', start);
        lines.push_back(note.substr(start, end == std::string::npos ? std::string::npos
                                                                    : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return lines;
}

int RowHeight(const SettingsCardRow& row)
{
    return row.sublabel.empty() ? kSettingsCardRowHeight : kSubRowHeight;
}

int BlockHeight(const SettingsCardSection& section)
{
    switch (section.kind) {
        case SettingsCardSectionKind::kButton:
            return kButtonHeight;
        case SettingsCardSectionKind::kCustom:
            return section.custom_height;
        case SettingsCardSectionKind::kCard:
        default: {
            int h = 2 * kCardPadding;
            for (const SettingsCardRow& row : section.rows) {
                h += RowHeight(row);
            }
            return h;
        }
    }
}

int FocusCount(const SettingsCardSection& section)
{
    switch (section.kind) {
        case SettingsCardSectionKind::kButton:
            return 1;
        case SettingsCardSectionKind::kCustom:
            return section.custom_focus_count;
        case SettingsCardSectionKind::kCard:
        default:
            return static_cast<int>(section.rows.size());
    }
}

int NoteTop(const SettingsCardSection& section, const UiRect& block)
{
    return block.bottom() + (section.kind == SettingsCardSectionKind::kButton ? 24 : 8);
}

// Unscrolled geometry of every section.
struct SectionGeometry {
    int label_y = 0;
    UiRect block = {};
    int note_y = 0;
    int bottom = 0;  // block or note bottom
    int first_focus = 0;
};

std::vector<SectionGeometry> Measure(int origin_y, const SettingsCardListState& state)
{
    std::vector<SectionGeometry> out;
    int y = origin_y;
    int focus = 0;
    for (size_t s = 0; s < state.sections.size(); ++s) {
        const SettingsCardSection& section = state.sections[s];
        if (s > 0) {
            y += section.gap_before >= 0 ? section.gap_before : state.section_gap;
        }
        SectionGeometry g = {};
        g.first_focus = focus;
        g.label_y = y;
        if (!section.title.empty()) {
            y += kLabelHeight;
        }
        g.block = {kMargin, y, kCardWidth, BlockHeight(section)};
        y = g.block.bottom();
        const std::vector<std::string> lines = NoteLines(section.note);
        if (!lines.empty()) {
            g.note_y = NoteTop(section, g.block);
            y = g.note_y + (static_cast<int>(lines.size()) * kNotePitch) + 2;
        }
        g.bottom = y;
        focus += FocusCount(section);
        out.push_back(g);
    }
    return out;
}

// Unscrolled rect of focus position `index` (row, button or custom block), plus its section.
bool FocusRect(const SettingsCardListState& state, const std::vector<SectionGeometry>& geo,
               int index, UiRect* rect, size_t* section_index)
{
    for (size_t s = 0; s < state.sections.size(); ++s) {
        const SettingsCardSection& section = state.sections[s];
        const int count = FocusCount(section);
        if (index < geo[s].first_focus || index >= geo[s].first_focus + count) {
            continue;
        }
        *section_index = s;
        if (section.kind != SettingsCardSectionKind::kCard) {
            *rect = geo[s].block;
            return true;
        }
        int row_y = geo[s].block.y + kCardPadding;
        for (int r = 0; r < index - geo[s].first_focus; ++r) {
            row_y += RowHeight(section.rows[static_cast<size_t>(r)]);
        }
        *rect = {geo[s].block.x, row_y, geo[s].block.width,
                 RowHeight(section.rows[static_cast<size_t>(index - geo[s].first_focus)])};
        return true;
    }
    return false;
}

void DrawRow(uint8_t* fb, int rw, int rh, int pw, int ph, const UiRect& card, int row_y,
             const SettingsCardRow& row, bool selected, bool compact)
{
    const int h = RowHeight(row);
    const bool sub = !row.sublabel.empty();
    if (selected) {
        FillRoundedPortraitRect(fb, rw, rh, pw, ph,
                                {card.x + kCardPadding, row_y, card.width - 8, h},
                                design::layout::kCornerRadius, kBlack);
    }
    const uint8_t label_tone = selected ? kWhite : (row.disabled ? kGreyText : kBlack);
    const uint8_t value_tone = selected ? kGrey : kGreyText;
    const int label_y = row_y + (sub ? 10 : 14);
    DrawTypographyText(fb, rw, rh, pw, ph, card.x + 20, label_y,
                       FitLabelText(kLabelRole, row.label, sub ? 300 : 260), kLabelRole,
                       label_tone);
    if (row.strike) {
        const int w = std::min(260, MeasureText(kLabelRole, row.label));
        FillPortraitRect(fb, rw, rh, pw, ph, {card.x + 20, label_y + 13, w, 2}, label_tone);
    }
    if (sub) {
        DrawTypographyText(fb, rw, rh, pw, ph, card.x + 20, row_y + 38,
                           FitLabelText(kValueRole, row.sublabel, 330), kValueRole, value_tone);
    }
    int right = card.right() - 20;
    if (row.accessory == SettingsCardAccessory::kToggle) {
        const int w = compact ? 46 : 60;
        right -= w;
        DrawSettingsToggle(fb, rw, rh, pw, ph, right, row_y + 12, row.toggle_on, selected, compact,
                           row.disabled && !selected);
        right -= 14;
    } else if (row.accessory == SettingsCardAccessory::kChevron) {
        right -= 30;
        const EmbeddedImageAsset* chevron = project_assets::GetIcon(EmbeddedIconId::kChevronRight);
        DrawScaledPortraitMonoAsset(fb, rw, rh, pw, ph, {right, row_y + (h - 28) / 2, 28, 28},
                                    chevron,
                                    selected ? kWhite : (row.disabled ? kGreyText : kBlack));
        right -= 10;
    }
    if (!row.value.empty()) {
        const std::string value =
            FitLabelText(kValueRole, row.value, std::max(0, right - (card.x + 164)));
        const int w = MeasureText(kValueRole, value);
        DrawTypographyText(fb, rw, rh, pw, ph, right - w, row_y + (sub ? 22 : 17), value,
                           kValueRole, value_tone);
    }
}

}  // namespace

int SettingsCardListRowCount(const SettingsCardListState& state)
{
    int count = 0;
    for (const SettingsCardSection& section : state.sections) {
        count += FocusCount(section);
    }
    return count;
}

int SettingsCardListScroll(int origin_y, int clip_bottom, const SettingsCardListState& state)
{
    const std::vector<SectionGeometry> geo = Measure(origin_y, state);
    if (geo.empty()) {
        return 0;
    }
    // A little air under the last block, so its note never sits on the cut line.
    const int content_bottom = geo.back().bottom + 16;
    const int max_scroll = std::max(0, content_bottom - clip_bottom);
    // Nothing in the list focused = the footer has focus, reached by stepping past the last
    // row: stay at the bottom (no jump back to the top of the page).
    if (state.selected_index < 0) {
        return max_scroll;
    }
    UiRect rect = {};
    size_t section = 0;
    if (!FocusRect(state, geo, state.selected_index, &rect, &section)) {
        return 0;
    }
    // Last focus position of the whole list: scroll all the way down, so whatever sits under it
    // (notes, a QR block without a focus stop) can be read before focus moves on to Home.
    if (state.selected_index == SettingsCardListRowCount(state) - 1) {
        return max_scroll;
    }
    // Keep the whole section block visible where it fits, and its note with the last rows.
    int bottom = rect.bottom() + 8;
    const int last_focus =
        geo[section].first_focus + FocusCount(state.sections[section]) - 1;
    if (state.selected_index == last_focus) {
        bottom = std::max(bottom, geo[section].bottom + 8);
    }
    int top = rect.y - 4;
    if (state.selected_index == geo[section].first_focus) {
        top = geo[section].label_y;
    }
    int scroll = std::max(0, bottom - clip_bottom);
    scroll = std::min(scroll, std::max(0, top - origin_y));
    return std::clamp(scroll, 0, max_scroll);
}

std::vector<SettingsCardBlockPlacement> SettingsCardListPlacements(
    int origin_y, int clip_bottom, const SettingsCardListState& state)
{
    const int scroll = SettingsCardListScroll(origin_y, clip_bottom, state);
    std::vector<SettingsCardBlockPlacement> out;
    for (const SectionGeometry& g : Measure(origin_y, state)) {
        SettingsCardBlockPlacement p = {};
        p.block = {g.block.x, g.block.y - scroll, g.block.width, g.block.height};
        p.first_focus = g.first_focus;
        out.push_back(p);
    }
    return out;
}

void DrawSettingsToggle(uint8_t* framebuffer,
                        int raw_width,
                        int raw_height,
                        int portrait_width,
                        int portrait_height,
                        int x,
                        int y,
                        bool on,
                        bool inverted,
                        bool compact,
                        bool disabled)
{
    const int w = compact ? 46 : 60;
    const int h = compact ? 26 : 30;
    const int knob = compact ? 18 : 22;
    const UiRect pill = {x, y, w, h};
    uint8_t ink = inverted ? kWhite : kBlack;
    const uint8_t paper = inverted ? kBlack : kWhite;
    if (disabled) {
        ink = kGrey;
        on = false;
    }
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            pill, h / 2, on ? ink : paper);
    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              pill, h / 2, 2, ink);
    const UiRect k = {on ? x + w - 4 - knob : x + 4, y + 4, knob, knob};
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height, k,
                            knob / 2, on ? paper : ink);
}

void DrawSettingsScrollbar(uint8_t* framebuffer,
                           int raw_width,
                           int raw_height,
                           int portrait_width,
                           int portrait_height,
                           const UiRect& track,
                           int content_height,
                           int scroll)
{
    if (content_height <= track.height || track.height <= 8) {
        return;
    }
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            track, 2, kGrey);
    const int inner = track.height - 8;
    const int thumb_h = std::max(24, (inner * track.height) / content_height);
    const int thumb_y =
        track.y + 4 + std::min(inner - thumb_h, (scroll * inner) / content_height);
    FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                            {track.x, thumb_y, track.width, thumb_h}, 2, kBlack);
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
    const std::vector<SectionGeometry> geo = Measure(origin_y, state);
    const int scroll = SettingsCardListScroll(origin_y, clip_bottom, state);
    int last_bottom = origin_y;
    {
        ScopedVerticalClip clip(origin_y, clip_bottom);
        for (size_t s = 0; s < state.sections.size(); ++s) {
            const SettingsCardSection& section = state.sections[s];
            const SectionGeometry& g = geo[s];
            const UiRect block = {g.block.x, g.block.y - scroll, g.block.width, g.block.height};
            last_bottom = g.bottom - scroll;
            if (g.label_y - scroll >= clip_bottom || g.bottom - scroll < origin_y) {
                continue;
            }
            if (!section.title.empty()) {
                DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                                   portrait_height, kMargin + 4, g.label_y - scroll,
                                   Upper(section.title), kSectionRole, kBlack);  // black: grey caps are too faint
            }
            const auto selected_at = [&](int offset) {
                return state.selected_index == g.first_focus + offset;
            };
            switch (section.kind) {
                case SettingsCardSectionKind::kButton: {
                    const bool selected = selected_at(0) && !section.disabled;
                    FillRoundedPortraitRect(
                        framebuffer, raw_width, raw_height, portrait_width, portrait_height, block,
                        design::layout::kCornerRadius,
                        selected ? kBlack : (section.disabled ? kWhite : kGrey));
                    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                              portrait_height, block,
                                              design::layout::kCornerRadius, 2,
                                              section.disabled ? kGrey : kBlack);
                    const int w = MeasureText(kButtonRole, section.button_label);
                    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                                       portrait_height, block.x + (block.width - w) / 2,
                                       block.y + 12, section.button_label, kButtonRole,
                                       selected ? kWhite : (section.disabled ? kGrey : kBlack));
                    break;
                }
                case SettingsCardSectionKind::kCustom:
                    if (section.custom_border) {
                        DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height,
                                                  portrait_width, portrait_height, block,
                                                  design::layout::kCornerRadius, 2, kBlack);
                    }
                    break;
                case SettingsCardSectionKind::kCard:
                default: {
                    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                              portrait_height, block,
                                              design::layout::kCornerRadius, 2, kBlack);
                    int row_y = block.y + kCardPadding;
                    const int rows = static_cast<int>(section.rows.size());
                    for (int r = 0; r < rows; ++r) {
                        const SettingsCardRow& row = section.rows[static_cast<size_t>(r)];
                        const int h = RowHeight(row);
                        if (r + 1 < rows && !selected_at(r) && !selected_at(r + 1)) {
                            FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                             portrait_height,
                                             {block.x + 16, row_y + h, block.width - 32, 1},
                                             kGrey);
                        }
                        DrawRow(framebuffer, raw_width, raw_height, portrait_width,
                                portrait_height, block, row_y, row, selected_at(r),
                                state.compact_toggles);
                        row_y += h;
                    }
                    break;
                }
            }
            if (g.note_y > 0) {
                int y = g.note_y - scroll + 2;
                for (const std::string& line : NoteLines(section.note)) {
                    DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width,
                                       portrait_height, kMargin, y, line, kNoteRole, kGreyText);
                    y += kNoteLinePitch;
                }
            }
        }
    }
    if (state.scrollbar && !geo.empty()) {
        const UiRect track = {470, origin_y, 4, clip_bottom - origin_y};
        DrawSettingsScrollbar(framebuffer, raw_width, raw_height, portrait_width,
                              portrait_height, track, geo.back().bottom - origin_y, scroll);
    }
    return last_bottom;
}

}  // namespace epaper_ui
