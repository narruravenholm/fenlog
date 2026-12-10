#include "epaper_ui/timeline_list.h"

#include <algorithm>
#include <string>
#include <vector>

#include "asset_manifest.h"
#include "asset_types.h"
#include "drawn_icons.h"
#include "project_assets.h"
#include "render_utils.h"

// Fenlog Design master timelines (boards S20 Notes, S24 Todos, S95 Shopping, S29 Archive).
// Every group is always expanded; focus is a flat walk over the item rows (the selected row is
// highlighted grey, design "focus = fill on the item"). The list scrolls so the selected row stays
// above the content cut, with a white fade + down chevron and a right-hand scrollbar when cut.
// Coordinates below are the design's absolute ones, expressed relative to the timeline origin
// (x = 16 = side margin).

namespace epaper_ui {
namespace {

constexpr uint8_t kBlack = design::color::kBlack;
constexpr uint8_t kWhite = design::color::kWhite;
constexpr uint8_t kGrey = design::color::kSurfaceRaised;     // #BFBFBF
constexpr uint8_t kGreyText = design::color::kTextSecondary;  // #7F7F7F

// Day chip: black pill, Body 22/600 white, 36 high, 12 px side padding.
constexpr int kChipHeight = 36;
constexpr int kChipPadding = 12;
constexpr auto kChipRole = design::TypographyRole::kBody;

// Notes card (S20).
constexpr int kNoteCardHeight = 104;
constexpr int kNoteCardGap = 8;
constexpr int kNoteCardX = 16;  // 32 absolute
constexpr int kNoteRailX = 8;   // 24 absolute
constexpr auto kNoteTagRole = design::TypographyRole::kText16Bold;
constexpr auto kNoteBodyRole = design::TypographyRole::kText21;

// Todo row (S24).
constexpr int kTodoRowHeight = 52;
constexpr int kTodoRailX = 76;   // 92 absolute
constexpr int kTodoCheckX = 90;  // 106 absolute
constexpr int kTodoTextX = 132;  // 148 absolute
constexpr int kTodoCheckSize = 32;
constexpr auto kTodoTextRole = design::TypographyRole::kText21Bold;
constexpr auto kTodoDoneRole = design::TypographyRole::kText21;
constexpr auto kTodoTimeRole = design::TypographyRole::kText18Bold;

// Shopping row (S95) and archive row (S29).
constexpr int kShopRowHeight = 52;
constexpr int kShopCheckSize = 36;
constexpr auto kSectionRole = design::TypographyRole::kText14Bold;
constexpr auto kShopTextRole = design::TypographyRole::kText21;
constexpr int kArchiveRowHeight = 72;

constexpr int kGroupGap = 12;
constexpr int kScrollbarWidth = 4;

enum class BlockKind : uint8_t { kChip, kSection, kItem, kEmpty, kDoneDivider };

struct Block {
    BlockKind kind = BlockKind::kItem;
    int group = -1;
    int item = -1;
    int y = 0;  // virtual, relative to the list top
    int height = 0;
};

bool IsSelected(const TimelineListState& state, int group, int item)
{
    return state.active_group_index == group && state.selected_item_index == item;
}

int ItemHeight(TimelineVariant variant)
{
    switch (variant) {
        case TimelineVariant::kTodos:
            return kTodoRowHeight;
        case TimelineVariant::kShopping:
            return kShopRowHeight;
        case TimelineVariant::kArchive:
            return kArchiveRowHeight;
        case TimelineVariant::kNotes:
        default:
            return kNoteCardHeight + kNoteCardGap;
    }
}

bool HasAnyItem(const TimelineListState& state)
{
    for (const TimelineGroupState& group : state.groups) {
        if (!group.items.empty()) {
            return true;
        }
    }
    return false;
}

std::vector<Block> BuildBlocks(const TimelineListState& state, int view_height)
{
    std::vector<Block> blocks;
    const TimelineVariant variant = state.variant;
    int y = 0;
    if (!HasAnyItem(state)) {
        if (variant != TimelineVariant::kShopping && variant != TimelineVariant::kArchive &&
            !state.groups.empty()) {
            blocks.push_back({BlockKind::kChip, 0, -1, 0, kChipHeight});
            y = kChipHeight + kGroupGap;
        }
        blocks.push_back({BlockKind::kEmpty, -1, -1, y, std::max(0, view_height - y)});
        return blocks;
    }
    for (size_t g = 0; g < state.groups.size(); ++g) {
        const TimelineGroupState& group = state.groups[g];
        if (group.items.empty()) {
            continue;
        }
        const int gi = static_cast<int>(g);
        switch (variant) {
            case TimelineVariant::kShopping:
                // Gemini mode has one unnamed list: no header, the items start right under the
                // title. Server mode heads each category.
                if (!group.label_text.empty()) {
                    blocks.push_back({BlockKind::kSection, gi, -1, y, 22});
                    y += 22;
                }
                break;
            case TimelineVariant::kArchive:
                break;
            case TimelineVariant::kTodos:
                blocks.push_back({BlockKind::kChip, gi, -1, y, kChipHeight});
                y += kChipHeight + 8;
                break;
            case TimelineVariant::kNotes:
            default:
                blocks.push_back({BlockKind::kChip, gi, -1, y, kChipHeight});
                y += kChipHeight + kGroupGap;
                break;
        }
        for (size_t i = 0; i < group.items.size(); ++i) {
            // Plain shopping list: ticked items sit below a light grey rule.
            if (variant == TimelineVariant::kShopping && group.label_text.empty() && i > 0 &&
                group.items[i].accessory.checked && !group.items[i - 1].accessory.checked) {
                blocks.push_back({BlockKind::kDoneDivider, gi, -1, y, 17});
                y += 17;
            }
            const int h = ItemHeight(variant);
            blocks.push_back({BlockKind::kItem, gi, static_cast<int>(i), y, h});
            y += h;
        }
        if (variant == TimelineVariant::kNotes) {
            y += kGroupGap - kNoteCardGap + 8;  // card gap already added; 20 to the next chip
        } else if (variant != TimelineVariant::kArchive) {
            y += kGroupGap;
        }
    }
    return blocks;
}

int ContentHeight(const std::vector<Block>& blocks)
{
    int bottom = 0;
    for (const Block& block : blocks) {
        bottom = std::max(bottom, block.y + block.height);
    }
    return bottom;
}

// Smallest block-aligned offset that keeps the selected row (plus its chip when it is the first
// row of a group) fully inside the viewport.
int ScrollOffset(const TimelineListState& state, const std::vector<Block>& blocks, int view_height)
{
    int selected = -1;
    for (size_t i = 0; i < blocks.size(); ++i) {
        if (blocks[i].kind == BlockKind::kItem &&
            IsSelected(state, blocks[i].group, blocks[i].item)) {
            selected = static_cast<int>(i);
            break;
        }
    }
    if (selected < 0) {
        return 0;
    }
    int visible_bottom = blocks[selected].y + blocks[selected].height;
    if (state.variant == TimelineVariant::kNotes) {
        visible_bottom -= kNoteCardGap;
    }
    if (visible_bottom <= view_height) {
        return 0;
    }
    int top = blocks[selected].y;
    if (selected > 0 && blocks[selected - 1].kind != BlockKind::kItem) {
        top = blocks[selected - 1].y;
    }
    for (const Block& block : blocks) {
        if (block.y > top) {
            break;
        }
        if (visible_bottom - block.y <= view_height) {
            return block.y;
        }
    }
    return top;
}

using Fb = uint8_t*;

struct Canvas {
    Fb fb;
    int raw_width;
    int raw_height;
    int portrait_width;
    int portrait_height;
    int clip_top;
    int clip_bottom;

    bool Visible(int y, int h) const { return y >= clip_top && y + h <= clip_bottom; }
    void Fill(const UiRect& r, uint8_t tone) const
    {
        FillPortraitRect(fb, raw_width, raw_height, portrait_width, portrait_height, r, tone);
    }
    void FillRound(const UiRect& r, int radius, uint8_t tone) const
    {
        FillRoundedPortraitRect(fb, raw_width, raw_height, portrait_width, portrait_height, r,
                                radius, tone);
    }
    void Border(const UiRect& r, int radius, int thickness, uint8_t tone) const
    {
        DrawRoundedPortraitBorder(fb, raw_width, raw_height, portrait_width, portrait_height, r,
                                  radius, thickness, tone);
    }
    void Text(int x, int y, std::string_view text, design::TypographyRole role, uint8_t tone) const
    {
        DrawTypographyText(fb, raw_width, raw_height, portrait_width, portrait_height, x, y, text,
                           role, tone);
    }
    // Text with a 2 px white outline, for black text on the grey selected fill.
    void OutlinedText(int x, int y, std::string_view text, design::TypographyRole role) const
    {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                if ((dx != 0 || dy != 0) && (dx * dx + dy * dy) <= 5) {
                    Text(x + dx, y + dy, text, role, kWhite);
                }
            }
        }
        Text(x, y, text, role, kBlack);
    }
    void Icon(const UiRect& dest, const EmbeddedImageAsset* asset, uint8_t tone) const
    {
        if (asset == nullptr) {
            return;
        }
        if (asset->width == dest.width && asset->height == dest.height) {
            DrawPortraitMonoAsset(fb, raw_width, raw_height, portrait_width, portrait_height,
                                  dest.x, dest.y, asset, tone);
        } else {
            DrawScaledPortraitMonoAsset(fb, raw_width, raw_height, portrait_width,
                                        portrait_height, dest, asset, tone);
        }
    }
};

void DrawDashedBorder(const Canvas& c, const UiRect& r, int thickness, uint8_t tone)
{
    constexpr int kDash = 6;
    for (int x = r.x; x < r.right(); x += 2 * kDash) {
        const int w = std::min(kDash, r.right() - x);
        c.Fill({x, r.y, w, thickness}, tone);
        c.Fill({x, r.bottom() - thickness, w, thickness}, tone);
    }
    for (int y = r.y; y < r.bottom(); y += 2 * kDash) {
        const int h = std::min(kDash, r.bottom() - y);
        c.Fill({r.x, y, thickness, h}, tone);
        c.Fill({r.right() - thickness, y, thickness, h}, tone);
    }
}

void DrawStrike(const Canvas& c, int x, int y, std::string_view text, design::TypographyRole role,
                uint8_t tone)
{
    const int w = MeasureText(role, text);
    c.Fill({x, y + (LineHeight(role) / 2), w, 2}, tone);
}

std::vector<std::string> ClampLines(design::TypographyRole role, const std::string& text,
                                    int width, size_t max_lines)
{
    std::vector<std::string> lines = WrapTextToWidth(role, text, width);
    if (lines.size() > max_lines) {
        std::string rest;
        for (size_t i = max_lines - 1; i < lines.size(); ++i) {
            rest += (rest.empty() ? "" : " ") + lines[i];
        }
        lines.resize(max_lines);
        const std::string fitted = FitLabelText(role, rest, width);
        lines.back() = fitted.size() < rest.size() ? fitted : rest;
    }
    for (std::string& line : lines) {
        if (MeasureText(role, line) > width) {
            line = FitLabelText(role, line, width);
        }
    }
    return lines;
}

const EmbeddedImageAsset* CheckboxAsset(bool checked)
{
    return project_assets::GetIcon(checked ? EmbeddedIconId::kCheckboxChecked
                                           : EmbeddedIconId::kCheckboxUnchecked);
}

void DrawChip(const Canvas& c, int x, int y, const std::string& label)
{
    const int w = MeasureText(kChipRole, label) + (2 * kChipPadding);
    c.FillRound({x, y, w, kChipHeight}, design::layout::kCornerRadius, kBlack);
    c.Text(x + kChipPadding, y + (kChipHeight - LineHeight(kChipRole)) / 2, label, kChipRole,
           kWhite);
}

void DrawNoteCard(const Canvas& c, int ox, int y, const ListItemState& item, bool selected)
{
    const UiRect card = {ox + kNoteCardX, y, 432, kNoteCardHeight};
    const bool suggested = item.header.tag_suggested;
    if (selected) {
        c.FillRound(card, design::layout::kCornerRadius, kGrey);
    }
    if (suggested) {
        DrawDashedBorder(c, card, 2, kGreyText);
    }
    const int tx = card.x + 12;
    // Design S20: a suggested tag sits lower in its dashed card (tag +20, text +58).
    const int ty = y + (suggested ? 20 : 7);
    if (!item.header.tag_text.empty()) {
        const int text_w = MeasureText(kNoteTagRole, item.header.tag_text);
        const int icon_w = suggested ? 24 : 0;
        const UiRect tag = {tx, ty, text_w + 24 + icon_w, 30};
        c.FillRound(tag, design::layout::kCornerRadius, kWhite);
        if (suggested) {
            DrawDashedBorder(c, tag, 2, kBlack);
            c.Icon({tx + 6, ty + 4, 22, 22}, drawn_icons::Get(DrawnIconId::kSparkles), kBlack);
            c.Text(tag.right() + 10, ty + 6, "new tag", design::TypographyRole::kText16Bold,
                   selected ? kBlack : kGreyText);
        } else {
            c.Border(tag, design::layout::kCornerRadius, 2, kBlack);
        }
        c.Text(tx + 12 + icon_w, ty + 5, item.header.tag_text, kNoteTagRole, kBlack);
    } else {
        // No grey text on the grey focus fill: it is unreadable on e-paper.
        c.Text(tx, ty + 5, item.header.time_text, design::TypographyRole::kText16Bold,
               selected ? kBlack : kGreyText);
    }
    if (item.header.tag_icon_asset != nullptr) {
        c.Icon({card.right() - 36, ty, 28, 28}, item.header.tag_icon_asset, kBlack);
    }
    const std::vector<std::string> lines = ClampLines(kNoteBodyRole, item.body_text, 410, 2);
    int line_y = ty + 38;
    for (const std::string& line : lines) {
        if (selected) {
            c.OutlinedText(tx, line_y, line, kNoteBodyRole);
        } else {
            c.Text(tx, line_y, line, kNoteBodyRole, kBlack);
        }
        line_y += LineHeight(kNoteBodyRole);
    }
}

void DrawTodoRow(const Canvas& c, int ox, int y, const ListItemState& item, bool selected)
{
    const bool done = item.accessory.checked;
    const bool alarm = item.header.icon_asset != nullptr;
    if (selected) {
        c.FillRound({ox + kTodoCheckX - 8, y, 448 - (kTodoCheckX - 8), kTodoRowHeight},
                    design::layout::kCornerRadius, kGrey);
    }
    c.Fill({ox + kTodoRailX, y, 2, kTodoRowHeight}, kBlack);
    if (!item.header.time_text.empty()) {
        const int w = MeasureText(kTodoTimeRole, item.header.time_text);
        c.Text(ox + 64 - w, y + 14, item.header.time_text, kTodoTimeRole,
               alarm || selected ? kBlack : kGreyText);
    }
    if (alarm) {
        c.FillRound({ox + kTodoRailX - 5, y + 20, 12, 12}, 6, kBlack);
    }
    const UiRect box = {ox + kTodoCheckX, y + 10, kTodoCheckSize, kTodoCheckSize};
    if (selected) {
        c.FillRound({box.x - 2, box.y - 2, box.width + 4, box.height + 4}, 4, kWhite);
    }
    c.Icon(box, CheckboxAsset(done), done ? kGreyText : kBlack);
    const int right_reserve = (alarm ? 36 : 0) + (item.header.tag_icon_asset ? 32 : 0);
    const int text_w = 448 - kTodoTextX - right_reserve - 8;
    const auto role = done ? kTodoDoneRole : kTodoTextRole;
    const std::string text = FitLabelText(role, item.body_text, text_w);
    const int text_x = ox + kTodoTextX;
    if (done) {
        c.Text(text_x, y + 13, text, role, kGreyText);
        DrawStrike(c, text_x, y + 13, text, role, kGreyText);
    } else if (selected) {
        c.OutlinedText(text_x, y + 13, text, role);
    } else {
        c.Text(text_x, y + 13, text, role, kBlack);
    }
    int icon_x = ox + 420;
    if (alarm) {
        c.Icon({icon_x, y + 14, 24, 24}, drawn_icons::Get(DrawnIconId::kBell), kBlack);
        icon_x -= 30;
    }
    if (item.header.tag_icon_asset != nullptr) {
        c.Icon({icon_x, y + 14, 24, 24}, item.header.tag_icon_asset, kBlack);
    }
}

void DrawShopRow(const Canvas& c, int ox, int y, const ListItemState& item, bool selected)
{
    const bool done = item.accessory.checked;
    if (selected) {
        c.FillRound({ox + 16, y, 432, kShopRowHeight}, design::layout::kCornerRadius, kGrey);
        c.FillRound({ox + 24, y + 6, 40, 40}, design::layout::kCornerRadius, kWhite);
    }
    c.Icon({ox + 26, y + 8, kShopCheckSize, kShopCheckSize}, CheckboxAsset(done),
           done ? kGreyText : kBlack);
    const std::string text = FitLabelText(kShopTextRole, item.body_text, 350);
    if (done) {
        c.Text(ox + 76, y + 13, text, kShopTextRole, kGreyText);
        DrawStrike(c, ox + 76, y + 13, text, kShopTextRole, kGreyText);
    } else if (selected) {
        c.OutlinedText(ox + 76, y + 13, text, kShopTextRole);
    } else {
        c.Text(ox + 76, y + 13, text, kShopTextRole, kBlack);
    }
}

void DrawArchiveRow(const Canvas& c, int ox, int y, const ListItemState& item, bool selected)
{
    if (selected) {
        c.FillRound({ox, y, 448, kArchiveRowHeight - 1}, design::layout::kCornerRadius, kGrey);
    }
    c.Icon({ox + 8, y + 16, 32, 32}, CheckboxAsset(item.accessory.checked), kBlack);
    const std::string text = FitLabelText(kShopTextRole, item.body_text, 390);
    if (selected) {
        c.OutlinedText(ox + 52, y + 12, text, kShopTextRole);
    } else {
        c.Text(ox + 52, y + 12, text, kShopTextRole, kGreyText);
        DrawStrike(c, ox + 52, y + 12, text, kShopTextRole, kGreyText);
    }
    c.Text(ox + 52, y + 40, item.header.time_text, design::TypographyRole::kText16,
           selected ? kBlack : kGreyText);
    c.Fill({ox, y + kArchiveRowHeight - 1, 448, 1}, kGrey);
}

std::string UpperCase(std::string text)
{
    for (char& ch : text) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - 'a' + 'A');
        }
    }
    return text;
}

}  // namespace

TimelineLayout BuildTimelineLayout(int portrait_width,
                                   int portrait_height,
                                   int origin_x,
                                   int origin_y,
                                   const TimelineListState& state,
                                   const TimelineListStyle& style)
{
    (void)portrait_width;
    const int view_height =
        style.height > 0 ? style.height : std::max(0, portrait_height - origin_y);
    const std::vector<Block> blocks = BuildBlocks(state, view_height);
    const int offset = ScrollOffset(state, blocks, view_height);
    TimelineLayout layout = {};
    for (const Block& block : blocks) {
        const int y = origin_y + block.y - offset;
        if (block.y - offset < 0 || block.y - offset + block.height > view_height) {
            continue;
        }
        if (block.kind == BlockKind::kChip || block.kind == BlockKind::kSection) {
            TimelineGroupHit hit = {};
            hit.group_index = block.group;
            hit.focused = block.group == state.focused_group_index;
            hit.active = block.group == state.active_group_index;
            hit.chip_bounds = {origin_x, y, 120, block.height};
            layout.groups.push_back(hit);
        } else if (block.kind == BlockKind::kItem) {
            if (layout.groups.empty() || layout.groups.back().group_index != block.group) {
                TimelineGroupHit hit = {};
                hit.group_index = block.group;
                layout.groups.push_back(hit);
            }
            layout.groups.back().items.push_back({block.item, {origin_x, y, 448, block.height}});
        }
    }
    return layout;
}

void DrawTimelineList(uint8_t* framebuffer,
                      int raw_width,
                      int raw_height,
                      int portrait_width,
                      int portrait_height,
                      int origin_x,
                      int origin_y,
                      const TimelineListState& state,
                      const TimelineListStyle& style)
{
    if (framebuffer == nullptr) {
        return;
    }
    const int view_height =
        style.height > 0 ? style.height : std::max(0, portrait_height - origin_y);
    const std::vector<Block> blocks = BuildBlocks(state, view_height);
    const int offset = ScrollOffset(state, blocks, view_height);
    const int content_height = ContentHeight(blocks);
    const Canvas c = {framebuffer,  raw_width, raw_height, portrait_width, portrait_height,
                      origin_y,     origin_y + view_height};
    const int ox = origin_x;

    // Notes: one 1 px rail per day, from below the chip to the last card's bottom.
    if (state.variant == TimelineVariant::kNotes) {
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (blocks[i].kind != BlockKind::kChip) {
                continue;
            }
            int last = blocks[i].y + blocks[i].height + kGroupGap;
            for (size_t j = i + 1; j < blocks.size() && blocks[j].kind == BlockKind::kItem; ++j) {
                last = blocks[j].y + kNoteCardHeight;
            }
            if (blocks.size() > i + 1 && blocks[i + 1].kind == BlockKind::kEmpty) {
                last = view_height - 22 + offset;
            }
            const int top = std::max(blocks[i].y + blocks[i].height + kGroupGap, offset);
            const int bottom = std::min(last, offset + view_height);
            if (bottom > top) {
                c.Fill({ox + kNoteRailX, origin_y + top - offset, 1, bottom - top}, kBlack);
            }
        }
    }

    for (const Block& block : blocks) {
        const int y = origin_y + block.y - offset;
        switch (block.kind) {
            case BlockKind::kChip:
                if (c.Visible(y, block.height)) {
                    DrawChip(c, ox, y, state.groups[static_cast<size_t>(block.group)].label_text);
                }
                break;
            case BlockKind::kSection:
                if (c.Visible(y, block.height)) {
                    c.Text(ox + 4, y, UpperCase(
                                           state.groups[static_cast<size_t>(block.group)].label_text),
                           kSectionRole, kGreyText);
                }
                break;
            case BlockKind::kDoneDivider:
                if (c.Visible(y, block.height)) {
                    c.Fill({ox + 16, y + 6, 432, 2}, kGrey);
                }
                break;
            case BlockKind::kEmpty: {
                const UiRect area = {ox, y, 448, block.height};
                const EmbeddedImageAsset* icon = drawn_icons::Get(DrawnIconId::kSparkles);
                const int text_h = LineHeight(design::TypographyRole::kBody);
                const int total = 44 + 12 + text_h;
                const int top = area.y + std::max(0, (area.height - total) / 2);
                c.Icon({ox + (448 - 44) / 2, top, 44, 44}, icon, kBlack);
                const int w = MeasureText(design::TypographyRole::kBody, state.empty_state_text);
                c.Text(ox + (448 - w) / 2, top + 56, state.empty_state_text,
                       design::TypographyRole::kBody, kBlack);
                break;
            }
            case BlockKind::kItem: {
                const int visible_h = state.variant == TimelineVariant::kNotes
                                          ? kNoteCardHeight
                                          : block.height;
                if (!c.Visible(y, visible_h)) {
                    break;
                }
                const ListItemState& item = state.groups[static_cast<size_t>(block.group)]
                                                .items[static_cast<size_t>(block.item)];
                const bool selected = IsSelected(state, block.group, block.item);
                switch (state.variant) {
                    case TimelineVariant::kTodos:
                        DrawTodoRow(c, ox, y, item, selected);
                        break;
                    case TimelineVariant::kShopping:
                        DrawShopRow(c, ox, y, item, selected);
                        break;
                    case TimelineVariant::kArchive:
                        DrawArchiveRow(c, ox, y, item, selected);
                        break;
                    case TimelineVariant::kNotes:
                    default:
                        DrawNoteCard(c, ox, y, item, selected);
                        break;
                }
                break;
            }
        }
    }

    // Cut: scrollbar on the right, white fade + down chevron when more content is below.
    if (content_height > view_height) {
        const int track_top = origin_y;
        const int track_h = view_height;
        c.FillRound({ox + 454, track_top, kScrollbarWidth, track_h}, 2, kGrey);
        const int thumb_h = std::max(24, track_h * view_height / content_height);
        const int max_offset = content_height - view_height;
        const int thumb_y =
            track_top + (track_h - thumb_h) * std::min(offset, max_offset) / std::max(1, max_offset);
        c.FillRound({ox + 454, thumb_y, kScrollbarWidth, thumb_h}, 2, kBlack);
        if (offset + view_height < content_height) {
            const int cut = origin_y + view_height;
            c.Fill({ox, cut - 10, 440, 10}, kWhite);
            c.Icon({ox + (448 - 28) / 2, cut - 14, 28, 28},
                   drawn_icons::Get(DrawnIconId::kChevronDown), kBlack);
        }
    }
}

}  // namespace epaper_ui
