#include "epaper_ui/select_modal.h"

#include <algorithm>
#include <string>
#include <vector>

#include "asset_manifest.h"
#include "design_tokens.h"
#include "drawn_icons.h"
#include "project_assets.h"
#include "render_utils.h"

// Fenlog design popups (Design master "Popup", boards S22 open note, S25 open todo, S22b new tag,
// S31 edit topics, S20i/S24i/S95i info): 400 wide at x 40, 2 px border, 8 px grey shadow.
//  - Action popup: title 26/900, optional body (21/600, 2 lines) + grey meta line + divider, then
//    48 px action rows (icon 28 + label); the selected row is a black pill.
//  - Info popup: the body is a list of "- " bullet lines; bullets with a dot, then a black
//    "Got it" button.
//  - Multi-select: rows with a check on the right for every checked item.

namespace epaper_ui {
namespace {

constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kWhite = design::color::kWhite;
constexpr uint8_t kGrey = design::color::kSurfaceRaised;
constexpr uint8_t kGreyText = design::color::kTextSecondary;

constexpr int kPanelX = 40;
constexpr int kPanelWidth = 400;
constexpr int kPad = 12;
constexpr int kInnerWidth = kPanelWidth - (2 * kPad);  // 376
constexpr int kActionTop = 150;
constexpr int kInfoTop = 96;
constexpr int kRowPitch = 48;
constexpr int kRowHeight = 42;
constexpr int kMaxVisibleRows = 7;

constexpr auto kTitleRole = design::TypographyRole::kLabelMediumBlack;  // 26/900
constexpr auto kBodyRole = design::TypographyRole::kText21;
constexpr auto kMetaRole = design::TypographyRole::kText16;
constexpr auto kRowRole = design::TypographyRole::kBody;  // 22/600
constexpr auto kBulletRole = design::TypographyRole::kText18;
constexpr int kBulletLine = 25;
constexpr int kTitleHeight = 33;
// Long body box (S22c): 384x290 at panel +8/+68, 19/600-ish text at a 27 px pitch.
constexpr auto kLongBodyRole = design::TypographyRole::kText18;
constexpr int kLongBodyPitch = 27;
constexpr int kLongBoxTop = 68;
constexpr int kLongBoxHeight = 290;
constexpr int kLongBoxTextInset = 12;
constexpr int kLongBoxTextWidth = 352;
constexpr int kLongBoxVisibleLines = (kLongBoxHeight - 20) / kLongBodyPitch;

std::vector<std::string> SplitLines(const std::string& text)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t end = text.find('\n', start);
        out.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return out;
}

// Info popup when every body line is a "- " bullet (or a "# " sub-heading).
const std::string kHeadingMark = "\x01";
constexpr auto kHeadingRole = design::TypographyRole::kText14Bold;

bool IsHeading(const std::string& bullet)
{
    return !bullet.empty() && bullet[0] == kHeadingMark[0];
}

std::string Upper(std::string text)
{
    for (char& c : text) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return text;
}

std::vector<std::string> Bullets(const SelectModalState& state)
{
    if (state.body_text.empty() || state.multi_select) {
        return {};
    }
    std::vector<std::string> bullets;
    for (const std::string& line : SplitLines(state.body_text)) {
        if (line.size() >= 2 && line[0] == '#' && line[1] == ' ') {
            // "# With a server" -- a grey caps sub-heading between bullet groups.
            bullets.push_back(kHeadingMark + line.substr(2));
            continue;
        }
        if (line.size() < 2 || line[0] != '-' || line[1] != ' ') {
            return {};
        }
        bullets.push_back(line.substr(2));
    }
    return bullets;
}

std::vector<std::string> BodyLines(const SelectModalState& state)
{
    std::vector<std::string> lines = WrapTextToWidth(kBodyRole, state.body_text, kInnerWidth);
    if (lines.size() > 2) {
        std::string rest;
        for (size_t i = 1; i < lines.size(); ++i) {
            rest += (rest.empty() ? "" : " ") + lines[i];
        }
        lines.resize(2);
        lines[1] = FitLabelText(kBodyRole, rest, kInnerWidth);
    }
    return lines;
}

bool IsLongBody(const SelectModalState& state)
{
    if (state.body_text.empty() || state.multi_select || !state.footnote_text.empty()) {
        return false;
    }
    if (!Bullets(state).empty()) {
        return false;
    }
    return WrapTextToWidth(kBodyRole, state.body_text, kInnerWidth).size() > 2;
}

std::vector<std::string> LongBodyLines(const SelectModalState& state)
{
    return WrapTextToWidth(kLongBodyRole, state.body_text, kLongBoxTextWidth);
}

struct Geometry {
    bool info = false;
    bool long_body = false;
    UiRect panel = {};
    int detail_top = 0;  // body (action) or first bullet (info)
    int divider_y = -1;
    int rows_top = 0;
    int first_row = 0;  // scroll offset into items
    int visible_rows = 0;
    int footnote_top = 0;
    std::vector<std::vector<std::string>> bullets = {};
};

Geometry BuildGeometry(int portrait_height, const SelectModalState& state)
{
    Geometry g = {};
    const int item_count = static_cast<int>(state.items.size());
    const std::vector<std::string> bullets = Bullets(state);
    g.info = !bullets.empty();
    if (g.info) {
        const int info_top = state.top_y > 0 ? state.top_y : kInfoTop;
        int y = info_top + kPad + kTitleHeight + 9;
        g.detail_top = y;
        for (const std::string& bullet : bullets) {
            if (IsHeading(bullet)) {
                y += 2;
                g.bullets.push_back({bullet});
                y += 20 + 8;
                continue;
            }
            // 340 px of the design's 19 px text: 322 px of the 18 px font wraps the same words.
            std::vector<std::string> lines = WrapTextToWidth(kBulletRole, bullet, 322);
            y += static_cast<int>(lines.size()) * kBulletLine + 16;
            g.bullets.push_back(std::move(lines));
        }
        g.rows_top = y + 3;
        g.visible_rows = item_count;
        const int height = (g.rows_top - info_top) + (item_count * (48 + 8)) - 8 + 14;
        g.panel = {kPanelX, info_top, kPanelWidth, height};
        return g;
    }

    int y = kPad + kTitleHeight;  // relative to panel top
    const bool has_detail = !state.body_text.empty() || !state.meta_text.empty();
    g.long_body = IsLongBody(state);
    if (g.long_body) {
        // S22c: grey meta under the title, the text box, divider, actions.
        g.detail_top = 40;
        y = kLongBoxTop + kLongBoxHeight + 14;
        g.divider_y = y;
        y += 1 + 11;
    } else if (has_detail && state.body_text.empty() && !state.footnote_text.empty()) {
        // Topic popups (S97b/S97c): grey meta right under the title, no divider.
        g.detail_top = y + 1;
        y += 1 + 20 + 9;
    } else if (has_detail) {
        y += 5;
        g.detail_top = y;
        if (!state.body_text.empty()) {
            y += static_cast<int>(BodyLines(state).size()) * LineHeight(kBodyRole);
        }
        if (!state.meta_text.empty()) {
            y += 10 + 20;
        }
        y += 12;
        g.divider_y = y;
        y += 1 + 11;
    } else {
        y += 12;
    }
    g.visible_rows = std::min(item_count, kMaxVisibleRows);
    const int selected = std::clamp(state.selected_index, 0, std::max(0, item_count - 1));
    if (selected >= g.visible_rows) {
        g.first_row = selected - g.visible_rows + 1;
    }
    int height = y + (g.visible_rows * kRowPitch) + 6;
    if (!state.footnote_text.empty()) {
        const int lines = static_cast<int>(SplitLines(state.footnote_text).size());
        g.footnote_top = y + (g.visible_rows * kRowPitch) - 6 + 27;
        height = g.footnote_top + lines * 23 + 36;
    }
    // Multi-select (S31 edit topics) sits lower, at y 246, when it fits.
    int top = state.bottom_y > 0 ? state.bottom_y - height
              : state.multi_select && 246 + height <= design::layout::kFooterTop - 8 ? 246
                                                                                  : kActionTop;
    if (state.bottom_y <= 0 &&
        (state.centered || top + height > design::layout::kFooterTop - 8)) {
        top = std::max(design::layout::kStatusBarHeight + 8, (portrait_height - height) / 2);
    }
    if (g.long_body && state.bottom_y <= 0) {
        top = design::layout::kStatusBarHeight + 20;  // S22c: panel at y 64
    }
    g.panel = {kPanelX, top, kPanelWidth, height};
    g.detail_top += top;
    if (g.divider_y >= 0) {
        g.divider_y += top;
    }
    g.rows_top = top + y;
    if (g.footnote_top > 0) {
        g.footnote_top += top;
    }
    return g;
}

UiRect RowBounds(const Geometry& g, int index)
{
    if (g.info) {
        return {kPanelX + 20, g.rows_top + (index * 56), 360, 48};
    }
    const int visual = index - g.first_row;
    if (visual < 0 || visual >= g.visible_rows) {
        return {};
    }
    return {kPanelX + kPad, g.rows_top + (visual * kRowPitch), kInnerWidth, kRowHeight};
}

bool Contains(const std::string& haystack, const char* needle)
{
    return haystack.find(needle) != std::string::npos;
}

// Design action icons, picked from the label.
const EmbeddedImageAsset* ActionIcon(const std::string& label)
{
    if (Contains(label, "Follow")) {
        return project_assets::GetIcon(EmbeddedIconId::kSticky);
    }
    if (Contains(label, "topic") || Contains(label, "tag") || Contains(label, "Tag")) {
        if (Contains(label, "No tag")) {
            return project_assets::GetIcon(EmbeddedIconId::kClose);
        }
        return drawn_icons::Get(DrawnIconId::kTag);
    }
    if (Contains(label, "Delete") || Contains(label, "delete") || Contains(label, "Remove") ||
        Contains(label, "Discard")) {
        return project_assets::GetIcon(EmbeddedIconId::kDelete);
    }
    if (Contains(label, "Alarm") || Contains(label, "alarm")) {
        return drawn_icons::Get(Contains(label, "off") ? DrawnIconId::kBellOff : DrawnIconId::kBell);
    }
    if (Contains(label, "Loud")) {
        return drawn_icons::Get(DrawnIconId::kLoud);
    }
    if (Contains(label, "Quiet")) {
        return drawn_icons::Get(DrawnIconId::kQuiet);
    }
    if (Contains(label, "voice") || Contains(label, "Record")) {
        return project_assets::GetIcon(EmbeddedIconId::kMicOn);
    }
    if (Contains(label, "Restore") || Contains(label, "Undo")) {
        return drawn_icons::Get(DrawnIconId::kRestore);
    }
    if (Contains(label, "Cancel") || Contains(label, "Close") || Contains(label, "Back")) {
        return project_assets::GetIcon(EmbeddedIconId::kClose);
    }
    if (Contains(label, "Complete") || Contains(label, "Done") || Contains(label, "Keep") ||
        Contains(label, "OK") || Contains(label, "Save") || Contains(label, "Yes")) {
        return project_assets::GetIcon(EmbeddedIconId::kCheck);
    }
    return nullptr;
}

}  // namespace

bool SelectModalHasLongBody(const SelectModalState& state)
{
    return IsLongBody(state);
}

int SelectModalBodyMaxScroll(const SelectModalState& state)
{
    if (!IsLongBody(state)) {
        return 0;
    }
    return std::max(0, static_cast<int>(LongBodyLines(state).size()) - kLongBoxVisibleLines);
}

UiRect SelectModalPanelBounds(int portrait_width,
                              int portrait_height,
                              const SelectModalState& state)
{
    (void)portrait_width;
    if (!state.visible || state.items.empty()) {
        return {};
    }
    return BuildGeometry(portrait_height, state).panel;
}

UiRect SelectModalItemBounds(int portrait_width,
                             int portrait_height,
                             const SelectModalState& state,
                             int index)
{
    (void)portrait_width;
    if (!state.visible || index < 0 || index >= static_cast<int>(state.items.size())) {
        return {};
    }
    return RowBounds(BuildGeometry(portrait_height, state), index);
}

int HitTestSelectModalItem(int portrait_width,
                           int portrait_height,
                           const SelectModalState& state,
                           int x,
                           int y,
                           bool* hit)
{
    if (hit != nullptr) {
        *hit = false;
    }
    for (int index = 0; index < static_cast<int>(state.items.size()); ++index) {
        const UiRect bounds = SelectModalItemBounds(portrait_width, portrait_height, state, index);
        if (!bounds.IsEmpty() && bounds.Contains(x, y)) {
            if (hit != nullptr) {
                *hit = true;
            }
            return index;
        }
    }
    return -1;
}

void DrawSelectModal(uint8_t* framebuffer,
                     int raw_width,
                     int raw_height,
                     int portrait_width,
                     int portrait_height,
                     const SelectModalState& state)
{
    if (framebuffer == nullptr || !state.visible || state.items.empty()) {
        return;
    }
    const Geometry g = BuildGeometry(portrait_height, state);
    const UiRect& panel = g.panel;
    auto fill = [&](const UiRect& r, uint8_t tone) {
        FillPortraitRect(framebuffer, raw_width, raw_height, portrait_width, portrait_height, r,
                         tone);
    };
    auto fill_round = [&](const UiRect& r, uint8_t tone) {
        FillRoundedPortraitRect(framebuffer, raw_width, raw_height, portrait_width,
                                portrait_height, r, design::layout::kCornerRadius, tone);
    };
    auto text = [&](int x, int y, const std::string& s, design::TypographyRole role, uint8_t tone) {
        DrawTypographyText(framebuffer, raw_width, raw_height, portrait_width, portrait_height, x,
                           y, s, role, tone);
    };
    auto icon = [&](const UiRect& r, const EmbeddedImageAsset* asset, uint8_t tone) {
        if (asset != nullptr) {
            DrawScaledPortraitMonoAsset(framebuffer, raw_width, raw_height, portrait_width,
                                        portrait_height, r, asset, tone);
        }
    };

    if (state.multi_select) {
        // S31 scrim: the page under the popup is washed out (55 % white), every other pixel
        // of the content area turned white.
        for (int y = design::layout::kStatusBarHeight; y < portrait_height; ++y) {
            for (int x = (y & 1); x < portrait_width; x += 2) {
                DrawPortraitPixel(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, x, y, false);
            }
        }
    }
    fill({panel.x + 8, panel.y + 8, panel.width, panel.height}, kGrey);
    fill_round(panel, kWhite);
    DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width, portrait_height,
                              panel, design::layout::kCornerRadius, 2, kBlack);
    if (!state.title_text.empty()) {
        text(panel.x + kPad, panel.y + kPad,
             FitLabelText(kTitleRole, state.title_text, kInnerWidth), kTitleRole, kBlack);
    }

    if (g.info) {
        int y = g.detail_top;
        for (const std::vector<std::string>& lines : g.bullets) {
            if (!lines.empty() && IsHeading(lines[0])) {
                y += 2;
                text(kPanelX + 20, y, Upper(lines[0].substr(1)), kHeadingRole, kGreyText);
                y += 20 + 8;
                continue;
            }
            fill_round({kPanelX + 20, y + 9, 8, 8}, kBlack);
            for (const std::string& line : lines) {
                text(kPanelX + 40, y, line, kBulletRole, kBlack);
                y += kBulletLine;
            }
            y += 16;
        }
        for (int index = 0; index < static_cast<int>(state.items.size()); ++index) {
            const UiRect button = RowBounds(g, index);
            const bool selected = index == state.selected_index;
            fill_round(button, selected ? kBlack : kGrey);
            DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                      portrait_height, button, design::layout::kCornerRadius, 2,
                                      kBlack);
            const std::string& label = state.items[static_cast<size_t>(index)].label_text;
            const int w = MeasureText(kRowRole, label);
            text(button.x + (button.width - w) / 2, button.y + 10, label, kRowRole,
                 selected ? kWhite : kBlack);
        }
        return;
    }

    if (g.long_body) {
        if (!state.meta_text.empty()) {
            text(panel.x + kPad, g.detail_top, FitLabelText(kMetaRole, state.meta_text, kInnerWidth),
                 kMetaRole, kGreyText);
        }
        const UiRect box = {panel.x + 8, panel.y + kLongBoxTop, kPanelWidth - 16, kLongBoxHeight};
        DrawRoundedPortraitBorder(framebuffer, raw_width, raw_height, portrait_width,
                                  portrait_height, box, design::layout::kCornerRadius,
                                  state.body_focused ? 3 : 2, kBlack);
        const std::vector<std::string> lines = LongBodyLines(state);
        const int total = static_cast<int>(lines.size());
        const int first = std::clamp(state.body_scroll, 0,
                                     std::max(0, total - kLongBoxVisibleLines));
        int ly = box.y + 10;
        for (int i = first; i < total && i < first + kLongBoxVisibleLines; ++i) {
            text(box.x + kLongBoxTextInset, ly, lines[static_cast<size_t>(i)], kLongBodyRole,
                 kBlack);
            ly += kLongBodyPitch;
        }
        if (total > kLongBoxVisibleLines) {
            const UiRect track = {box.right() - 12, box.y + 8, 4, box.height - 16};
            const int thumb = std::max(16, track.height * kLongBoxVisibleLines / total);
            const int max_first = total - kLongBoxVisibleLines;
            const int offset = (track.height - thumb) * first / std::max(1, max_first);
            fill(track, kGrey);
            fill({track.x, track.y + offset, 4, thumb}, kBlack);
        }
        fill({panel.x + kPad, g.divider_y, kInnerWidth, 1}, kGrey);
    } else if (!state.body_text.empty() || !state.meta_text.empty()) {
        int y = g.detail_top;
        for (const std::string& line : BodyLines(state)) {
            text(panel.x + kPad, y, line, kBodyRole, kBlack);
            y += LineHeight(kBodyRole);
        }
        if (!state.meta_text.empty()) {
            const int meta_y = state.body_text.empty() && !state.footnote_text.empty() ? g.detail_top
                                                                                       : y + 10;
            text(panel.x + kPad, meta_y, FitLabelText(kMetaRole, state.meta_text, kInnerWidth),
                 kMetaRole, kGreyText);
        }
        if (g.divider_y >= 0) {
            fill({panel.x + kPad, g.divider_y, kInnerWidth, 1}, kGrey);
        }
    }
    if (g.footnote_top > 0) {
        int fy = g.footnote_top;
        for (const std::string& line : SplitLines(state.footnote_text)) {
            text(panel.x + kPad, fy, line, design::TypographyRole::kText16, kGreyText);
            fy += 23;
        }
    }

    for (int index = g.first_row; index < g.first_row + g.visible_rows; ++index) {
        const SelectModalItemState& item = state.items[static_cast<size_t>(index)];
        const UiRect row = RowBounds(g, index);
        const bool selected = index == state.selected_index && !(g.long_body && state.body_focused);
        const uint8_t ink = selected ? kWhite : kBlack;
        if (selected) {
            fill_round(row, kBlack);
        }
        int label_x = row.x + 12;
        if (state.multi_select && item.is_submit) {
            // The closing row looks like every other popup's Close: X icon + label.
            icon({row.x + 10, row.y + 7, 28, 28}, ActionIcon(item.label_text), ink);
            text(row.x + 48, row.y + (kRowHeight - LineHeight(kRowRole)) / 2,
                 FitLabelText(kRowRole, item.label_text, row.right() - row.x - 48 - 44), kRowRole,
                 ink);
            continue;
        }
        if (state.multi_select) {
            // S31: 26/600 labels at x 65.
            const auto role = design::TypographyRole::kLabelMedium;
            text(row.x + 13, row.y + 4,
                 FitLabelText(role, item.label_text, row.right() - row.x - 13 - 50), role, ink);
            if (item.checked && !item.is_submit) {
                icon({row.right() - 49, row.y + 3, 36, 36},
                     project_assets::GetIcon(EmbeddedIconId::kCheck), ink);
            }
            continue;
        }
        {
            const EmbeddedImageAsset* asset = ActionIcon(item.label_text);
            if (asset != nullptr) {
                icon({row.x + 10, row.y + 7, 28, 28}, asset, ink);
                label_x = row.x + 48;
            }
        }
        text(label_x, row.y + (kRowHeight - LineHeight(kRowRole)) / 2,
             FitLabelText(kRowRole, item.label_text, row.right() - label_x - 44), kRowRole, ink);
        if (state.multi_select && item.checked && !item.is_submit) {
            icon({row.right() - 46, row.y + 3, 36, 36},
                 project_assets::GetIcon(EmbeddedIconId::kCheck), ink);
        }
    }
    if (g.first_row > 0 || g.first_row + g.visible_rows < static_cast<int>(state.items.size())) {
        // Scroll hint: thin bar on the right edge of the row block.
        const int total = static_cast<int>(state.items.size());
        const int track_h = g.visible_rows * kRowPitch - 6;
        const int thumb_h = std::max(16, track_h * g.visible_rows / total);
        const int thumb_y = g.rows_top + (track_h - thumb_h) * g.first_row /
                                             std::max(1, total - g.visible_rows);
        fill({panel.right() - 6, g.rows_top, 2, track_h}, kGrey);
        fill({panel.right() - 7, thumb_y, 4, thumb_h}, kBlack);
    }
}

}  // namespace epaper_ui
