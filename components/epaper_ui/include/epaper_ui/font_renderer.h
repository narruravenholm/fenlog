#ifndef EPAPER_UI_FONT_RENDERER_H_
#define EPAPER_UI_FONT_RENDERER_H_

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include "design_tokens.h"
#include "epaper_ui/bitmap_font.h"
#include "epaper_ui/generated_epaper_fonts.h"
#include "epaper_ui/generated_epaper_fonts_small.h"

namespace epaper_ui {

int MeasureText(design::TypographyRole role, std::string_view text);
int LineHeight(design::TypographyRole role);

namespace font_renderer_detail {

// The bitmap fonts are ASCII, plus (small FreeType sizes only, see
// scripts/generate_epaper_fonts_freetype.py) a few design symbols in private slots past DEL.
// Arrow, dashes, bullet and check mark use their slot when the font has it and an ASCII stand-in
// otherwise; the middle dot becomes kMiddleDot (drawn as a raised period); quotes and ellipsis
// their ASCII form; anything else a single '?'.
inline constexpr char kMiddleDot = '\x7F';
inline constexpr unsigned char kSlotArrow = 0x80;
inline constexpr unsigned char kSlotEnDash = 0x81;
inline constexpr unsigned char kSlotEmDash = 0x82;
inline constexpr unsigned char kSlotBullet = 0x83;
inline constexpr unsigned char kSlotCheck = 0x84;

inline std::string NormalizeText(std::string_view text, unsigned last_char = 126)
{
    const auto slot = [&](std::string& out, unsigned char code, const char* fallback) {
        if (last_char >= code) {
            out.push_back(static_cast<char>(code));
        } else {
            out.append(fallback);
        }
    };
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }
        const size_t len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
        uint32_t cp = (len == 1) ? c : (c & (0xFFU >> (len + 1)));
        for (size_t k = 1; k < len && i + k < text.size(); ++k) {
            cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3FU);
        }
        i += len;
        switch (cp) {
            case 0xB7:
            case 0x22C5:
                out.push_back(kMiddleDot);
                break;
            case 0x2022:
                if (last_char >= kSlotBullet) {
                    out.push_back(static_cast<char>(kSlotBullet));
                } else {
                    out.push_back(kMiddleDot);
                }
                break;
            case 0x2013:
                slot(out, kSlotEnDash, "-");
                break;
            case 0x2014:
                slot(out, kSlotEmDash, "-");
                break;
            case 0x2713:
                slot(out, kSlotCheck, "v");
                break;
            case 0x2212:
                out.push_back('-');
                break;
            case 0x2018:
            case 0x2019:
                out.push_back('\'');
                break;
            case 0x201C:
            case 0x201D:
                out.push_back('"');
                break;
            case 0x2026:
                out.append("...");
                break;
            case 0xA0:
                out.push_back(' ');
                break;
            case 0x2192:
                slot(out, kSlotArrow, "->");
                break;
            case 0x203A:  // single right angle quote, "Reading > Articles"
                out.push_back('>');
                break;
            default:
                out.push_back('?');
                break;
        }
    }
    return out;
}

struct FontSelection {
    const epaper_font::BitmapFont* font = nullptr;
    int tracking = 0;
    int scale_numerator = 1;
    int scale_denominator = 1;
    int line_height_override = 0;
};

inline int ScaleMetric(int value, const FontSelection& selection)
{
    const int64_t scaled = static_cast<int64_t>(value) * selection.scale_numerator;
    if (scaled >= 0) {
        return static_cast<int>((scaled + (selection.scale_denominator / 2)) /
                                selection.scale_denominator);
    }
    return -static_cast<int>(((-scaled) + (selection.scale_denominator / 2)) /
                             selection.scale_denominator);
}

inline FontSelection MakeFontSelection(const design::TypographySpec& spec,
                                       int base_size,
                                       const epaper_font::BitmapFont& semibold,
                                       const epaper_font::BitmapFont& bold,
                                       const epaper_font::BitmapFont& black)
{
    const epaper_font::BitmapFont* font = &semibold;
    switch (spec.weight) {
        case design::font_weight::kBlack:
            font = &black;
            break;
        case design::font_weight::kBold:
            font = &bold;
            break;
        case design::font_weight::kSemibold:
        default:
            font = &semibold;
            break;
    }

    return {
        .font = font,
        .tracking = 0,
        .scale_numerator = std::max(1, spec.size) * std::max(1, spec.scale),
        .scale_denominator = std::max(1, base_size),
        .line_height_override = spec.line_height_override,
    };
}

inline FontSelection FontForRole(design::TypographyRole role)
{
    const design::TypographySpec spec = design::TypographySpecForRole(role);
    // Small design sizes: native bitmaps, never scaled.
    if (spec.size == design::typography::k14) {
        return MakeFontSelection(spec, 14, epaper_fonts::kInter14SemiBold,
                                 epaper_fonts::kInter14Bold, epaper_fonts::kInter14Black);
    }
    if (spec.size == design::typography::k16) {
        return MakeFontSelection(spec, 16, epaper_fonts::kInter16SemiBold,
                                 epaper_fonts::kInter16Bold, epaper_fonts::kInter16Black);
    }
    if (spec.size == design::typography::k17) {
        return MakeFontSelection(spec, 17, epaper_fonts::kInter17SemiBold,
                                 epaper_fonts::kInter17Bold, epaper_fonts::kInter17Black);
    }
    if (spec.size == design::typography::k18) {
        return MakeFontSelection(spec, 18, epaper_fonts::kInter18SemiBold,
                                 epaper_fonts::kInter18Bold, epaper_fonts::kInter18Black);
    }
    if (spec.size == design::typography::k21) {
        return MakeFontSelection(spec, 21, epaper_fonts::kInter21SemiBold,
                                 epaper_fonts::kInter21Bold, epaper_fonts::kInter21Black);
    }
    if (spec.size == design::typography::k22) {
        return MakeFontSelection(spec, 22, epaper_fonts::kInter22SemiBold,
                                 epaper_fonts::kInter22Bold, epaper_fonts::kInter22Black);
    }
    if (spec.size == design::typography::k26) {
        return MakeFontSelection(spec, 26, epaper_fonts::kInter26SemiBold,
                                 epaper_fonts::kInter26Bold, epaper_fonts::kInter26Black);
    }
    if (spec.size == design::typography::k32) {
        return MakeFontSelection(spec, 32, epaper_fonts::kInter32SemiBold,
                                 epaper_fonts::kInter32Bold, epaper_fonts::kInter32Black);
    }
    if (spec.size == design::typography::k38) {
        return MakeFontSelection(spec, 38, epaper_fonts::kInter38SemiBold,
                                 epaper_fonts::kInter38Bold, epaper_fonts::kInter38Black);
    }
    if (spec.size == design::typography::k46) {
        return MakeFontSelection(spec, 46, epaper_fonts::kInter46SemiBold,
                                 epaper_fonts::kInter46Bold, epaper_fonts::kInter46Black);
    }
    if (spec.size == design::typography::k55) {
        return MakeFontSelection(spec, 55, epaper_fonts::kInter55SemiBold,
                                 epaper_fonts::kInter55Bold, epaper_fonts::kInter55Black);
    }

    return MakeFontSelection(spec, 165, epaper_fonts::kInter165SemiBold,
                             epaper_fonts::kInter165Bold, epaper_fonts::kInter165Black);
}

}  // namespace font_renderer_detail

// DrawPixelFn is a template parameter (rather than a std::function) so the compiler can inline
// the actual pixel write -- this runs on every glyph of every string on every screen redraw.
template <typename DrawPixelFn>
void DrawText(const DrawPixelFn& draw_pixel,
              int x,
              int y,
              std::string_view text_in,
              uint8_t color,
              design::TypographyRole role)
{
    using font_renderer_detail::FontForRole;
    using font_renderer_detail::ScaleMetric;

    const font_renderer_detail::FontSelection selection = FontForRole(role);
    const std::string normalized =
        font_renderer_detail::NormalizeText(text_in, selection.font->last_char);
    const std::string_view text = normalized;
    int cursor_x = x;
    for (size_t index = 0; index < text.size(); ++index) {
        const bool middle_dot = text[index] == font_renderer_detail::kMiddleDot;
        const epaper_font::GlyphBitmap* glyph =
            epaper_font::FindGlyph(*selection.font, middle_dot ? '.' : text[index]);
        if (glyph == nullptr) {
            continue;
        }

        const int glyph_x = cursor_x + ScaleMetric(glyph->bearing_x, selection);
        const int raise =
            middle_dot ? (ScaleMetric(selection.font->ascent, selection) * 3) / 10 : 0;
        const int glyph_y = y + ScaleMetric(selection.font->ascent, selection) -
                            ScaleMetric(glyph->bearing_y, selection) - raise;

        for (int row = 0; row < glyph->height; ++row) {
            const int row_start = glyph_y + ScaleMetric(row, selection);
            const int row_end = glyph_y + ScaleMetric(row + 1, selection);
            if (row_end <= row_start) {
                continue;
            }

            for (int col = 0; col < glyph->width; ++col) {
                const size_t bit_index = static_cast<size_t>(row) * glyph->width + col;
                const size_t byte_index = glyph->bitmap_offset + (bit_index / 8U);
                if (byte_index >= glyph->bitmap_offset + glyph->bitmap_byte_count) {
                    continue;
                }

                const uint8_t bit_mask = static_cast<uint8_t>(0x80U >> (bit_index % 8U));
                if ((selection.font->bitmaps[byte_index] & bit_mask) == 0) {
                    continue;
                }

                const int col_start = glyph_x + ScaleMetric(col, selection);
                const int col_end = glyph_x + ScaleMetric(col + 1, selection);
                if (col_end <= col_start) {
                    continue;
                }

                for (int scaled_y = row_start; scaled_y < row_end; ++scaled_y) {
                    for (int scaled_x = col_start; scaled_x < col_end; ++scaled_x) {
                        draw_pixel(scaled_x, scaled_y, color);
                    }
                }
            }
        }

        cursor_x += ScaleMetric(glyph->advance, selection);
        if (index + 1 < text.size()) {
            cursor_x += ScaleMetric(selection.tracking, selection);
        }
    }
}

}  // namespace epaper_ui

#endif  // EPAPER_UI_FONT_RENDERER_H_
