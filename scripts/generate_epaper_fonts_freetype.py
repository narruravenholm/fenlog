#!/usr/bin/env python3
"""Cross-platform bitmap font generator (FreeType), for the small Fenlog sizes.

generate_epaper_fonts.py renders with CoreText and only runs on macOS; its output
(generated_epaper_fonts.*) is left untouched. This script writes a second, independent pair of
files in the same epaper_font::BitmapFont format, rasterised 1-bit (no antialiasing) by FreeType:

    pip install freetype-py
    python3 scripts/generate_epaper_fonts_freetype.py \
        --header components/epaper_ui/include/epaper_ui/generated_epaper_fonts_small.h \
        --output components/epaper_ui/generated_epaper_fonts_small.cpp \
        fonts/Inter_18pt-SemiBold.ttf:kInter14SemiBold:14 ...

Run with no font specs to regenerate the default small set (14/16/18/21 px, three weights).
"""

from __future__ import annotations

import math
import sys
from dataclasses import dataclass
from pathlib import Path

import freetype

ASCII_FIRST = 32
ASCII_LAST = 126
# Design symbols past ASCII, in private slots after DEL (127 stays empty). Keep in sync with
# font_renderer_detail::NormalizeText in font_renderer.h.
EXTRA_GLYPHS = {
    0x80: "→",  # right arrow
    0x81: "–",  # en dash
    0x82: "—",  # em dash
    0x83: "•",  # bullet
    0x84: "✓",  # check mark
}
LAST_CHAR = max(EXTRA_GLYPHS)
ROOT = Path(__file__).resolve().parent.parent

DEFAULT_SPECS = [
    f"fonts/Inter_18pt-{weight}.ttf:kInter{size}{weight}:{size}"
    for size in (14, 16, 17, 18, 21)
    for weight in ("SemiBold", "Bold", "Black")
]


@dataclass(frozen=True)
class FontSpec:
    path: str
    symbol: str
    size: int


def parse_specs(raw_specs: list[str]) -> list[FontSpec]:
    specs = []
    for raw in raw_specs:
        path, symbol, size = raw.split(":", 2)
        specs.append(FontSpec(path=path, symbol=symbol, size=int(size)))
    return specs


def emit_byte_array(values: list[int], indent: str) -> str:
    lines: list[str] = []
    line = indent
    for index, value in enumerate(values):
        entry = f"0x{value:02X}"
        if index == 0:
            line += entry
        elif len(line) + len(entry) + 2 > 100:
            lines.append(line + ",")
            line = indent + entry
        else:
            line += ", " + entry
    lines.append(line)
    return "\n".join(lines)


def render_font(spec: FontSpec) -> list[str]:
    face = freetype.Face(str(ROOT / spec.path))
    # CoreText "size N" is N px at 72 dpi; match it so sizes line up with the existing fonts.
    face.set_char_size(spec.size * 64, 0, 72, 72)
    metrics = face.size
    ascent = max(1, math.ceil(metrics.ascender / 64))
    descent = max(0, math.ceil(-metrics.descender / 64))
    line_height = max(1, math.ceil(metrics.height / 64), ascent + descent)

    bitmaps: list[int] = []
    glyph_lines: list[str] = []
    for code in range(ASCII_FIRST, LAST_CHAR + 1):
        char = EXTRA_GLYPHS.get(code, chr(code))
        if code > ASCII_LAST and (code not in EXTRA_GLYPHS or face.get_char_index(char) == 0):
            glyph_lines.append("    {     0,    0,   0,   0,    0,    0,   0 },")
            continue
        face.load_char(char, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_MONO)
        glyph = face.glyph
        bmp = glyph.bitmap
        width, height = bmp.width, bmp.rows
        advance = int(round(glyph.advance.x / 64))
        packed: list[int] = []
        if width and height:
            bits = []
            for row in range(height):
                row_bytes = bmp.buffer[row * bmp.pitch:(row + 1) * bmp.pitch]
                for col in range(width):
                    bits.append((row_bytes[col >> 3] >> (7 - (col & 7))) & 1)
            for i in range(0, len(bits), 8):
                chunk = bits[i:i + 8] + [0] * (8 - len(bits[i:i + 8]))
                value = 0
                for bit in chunk:
                    value = (value << 1) | bit
                packed.append(value)
        offset = len(bitmaps)
        bitmaps.extend(packed)
        glyph_lines.append(
            "    { %5u, %4u, %3u, %3u, %4d, %4d, %3u },"
            % (offset, len(packed), width, height, glyph.bitmap_left if width else 0,
               glyph.bitmap_top if height else 0, advance)
        )

    out = [
        "namespace {",
        f"const epaper_font::GlyphBitmap {spec.symbol}_glyphs[] = {{",
        *glyph_lines,
        "};",
        "",
        f"const uint8_t {spec.symbol}_bitmaps[] = {{",
    ]
    if bitmaps:
        out.append(emit_byte_array(bitmaps, "    "))
    out += [
        "};",
        "}  // namespace",
        "",
        f"const epaper_font::BitmapFont {spec.symbol} = {{",
        f'    "{spec.symbol}",',
        f"    {ASCII_FIRST},",
        f"    {LAST_CHAR},",
        f"    {line_height},",
        f"    {ascent},",
        f"    {spec.symbol}_glyphs,",
        f"    {spec.symbol}_bitmaps,",
        "};",
        "",
    ]
    return out


def main(argv: list[str]) -> int:
    header = ROOT / "components/epaper_ui/include/epaper_ui/generated_epaper_fonts_small.h"
    output = ROOT / "components/epaper_ui/generated_epaper_fonts_small.cpp"
    raw: list[str] = []
    args = iter(argv[1:])
    for arg in args:
        if arg == "--header":
            header = Path(next(args))
        elif arg == "--output":
            output = Path(next(args))
        else:
            raw.append(arg)
    specs = parse_specs(raw or DEFAULT_SPECS)

    guard = "GENERATED_EPAPER_FONTS_SMALL_H"
    h = ["// Generated by scripts/generate_epaper_fonts_freetype.py -- do not edit.",
         f"#ifndef {guard}", f"#define {guard}", "", '#include "epaper_ui/bitmap_font.h"', "",
         "namespace epaper_fonts {", ""]
    h += [f"extern const epaper_font::BitmapFont {s.symbol};" for s in specs]
    h += ["", "}  // namespace epaper_fonts", "", f"#endif  // {guard}", ""]
    header.write_text("\n".join(h), encoding="utf-8")

    c = ["// Generated by scripts/generate_epaper_fonts_freetype.py -- do not edit.",
         '#include "epaper_ui/generated_epaper_fonts_small.h"', "", "namespace epaper_fonts {", ""]
    for spec in specs:
        c += render_font(spec)
    c += ["}  // namespace epaper_fonts", ""]
    output.write_text("\n".join(c), encoding="utf-8")
    print(f"wrote {len(specs)} fonts -> {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
