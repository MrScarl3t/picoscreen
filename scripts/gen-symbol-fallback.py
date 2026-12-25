#!/usr/bin/env python3
"""Generate the first-party LVGL symbol-only fallback font from bundled data.

Reads the read-only LVGL Montserrat source fonts and extracts only the
LV_SYMBOL_* glyphs referenced by PicoScreen, LVGL widgets, and the vendored
m3_factory templates. No external tools or downloads are used.
"""
from __future__ import annotations

import argparse
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LV_FONT_DIR = ROOT / "third_party/lvgl/src/font"
SYMBOL_DEF = ROOT / "third_party/lvgl/include/lvgl/font/lv_symbol_def.h"
OUT_C = ROOT / "src/ui/ps_ui_symbol_fonts.c"
OUT_H = ROOT / "src/ui/ps_ui_symbol_fonts.h"
SIZES = (10, 12, 14, 16, 18, 20, 22, 24, 28, 30, 34, 36)
SCAN_DIRS = (
    ROOT / "src",
    ROOT / "sim",
    ROOT / "tests",
    ROOT / "third_party/lvgl/src/widgets",
    ROOT / "third_party/m3_factory/templates",
)
SCAN_SUFFIXES = (".c", ".h")
IDENT_RE = re.compile(r"LV_SYMBOL_[A-Z0-9_]+")
DEFINE_RE = re.compile(
    r"#define\s+(LV_SYMBOL_[A-Z0-9_]+)\s+\"((?:\\x[0-9A-Fa-f]{2})+)\""
)
GLYPH_DSC_RE = re.compile(
    r"\{\s*\.bitmap_index\s*=\s*(\d+),\s*\.adv_w\s*=\s*(\d+),\s*"
    r"\.box_w\s*=\s*(\d+),\s*\.box_h\s*=\s*(\d+),\s*"
    r"\.ofs_x\s*=\s*(-?\d+),\s*\.ofs_y\s*=\s*(-?\d+)\s*\}"
)
HEX_RE = re.compile(r"0x[0-9A-Fa-f]+")
METRIC_RE = re.compile(r"\.line_height\s*=\s*(\d+)|\.base_line\s*=\s*(-?\d+)")
CAP_RE = re.compile(r"\.cap_height\s*=\s*(\d+)|\.x_height\s*=\s*(\d+)")


def used_symbol_names() -> set[str]:
    names: set[str] = set()
    for base in SCAN_DIRS:
        if not base.exists():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in SCAN_SUFFIXES:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            names.update(IDENT_RE.findall(text))
    return names


def symbol_codepoints() -> list[int]:
    text = SYMBOL_DEF.read_text(encoding="utf-8")
    names = used_symbol_names()
    mapped: dict[str, int] = {}
    for match in DEFINE_RE.finditer(text):
        raw = bytes.fromhex(match.group(2).replace("\\x", ""))
        mapped[match.group(1)] = ord(raw.decode("utf-8"))
    missing = sorted(name for name in names if name not in mapped)
    if missing:
        raise SystemExit(f"Unknown LV_SYMBOL names: {', '.join(missing)}")
    codepoints = {
        mapped[name]
        for name in names
        if mapped[name] >= 0xF000 and mapped[name] <= 0xF8FF
    }
    return sorted(codepoints)


def extract_array(text: str, marker: str) -> str:
    start = text.index(marker)
    body = text[start + len(marker):]
    return body[:body.index("};")]


def parse_source_font(size: int, codepoints: list[int]) -> dict:
    path = LV_FONT_DIR / f"lv_font_montserrat_{size}.c"
    text = path.read_text(encoding="utf-8")
    bitmap_values = ints_from_hex(extract_array(text, "glyph_bitmap[] = {"))
    dsc_values = [
        tuple(int(part) for part in match.groups())
        for match in GLYPH_DSC_RE.finditer(extract_array(text, "glyph_dsc[] = {"))
    ]
    unicode_values = ints_from_hex(extract_array(text, "unicode_list_1[] = {"))
    metrics = {m.group(1): int(m.group(2)) for m in re.finditer(
        r"\.(line_height|base_line|cap_height|x_height)\s*=\s*(-?\d+)", text
    )}
    glyphs: list[dict] = []
    for cp in codepoints:
        offset = cp - 176
        if offset < 0 or offset not in unicode_values:
            continue
        gid = 96 + unicode_values.index(offset)
        if gid >= len(dsc_values):
            raise SystemExit(f"Missing glyph descriptor U+{cp:04X} size {size}")
        bitmap_index, adv_w, box_w, box_h, ofs_x, ofs_y = dsc_values[gid]
        bits = box_w * box_h * 4
        length = (bits + 7) // 8
        data = bytes(bitmap_values[bitmap_index:bitmap_index + length])
        if len(data) != length:
            raise SystemExit(f"Short glyph bitmap U+{cp:04X} size {size}")
        glyphs.append({
            "cp": cp,
            "adv_w": adv_w,
            "box_w": box_w,
            "box_h": box_h,
            "ofs_x": ofs_x,
            "ofs_y": ofs_y,
            "data": data,
        })
    return {"metrics": metrics, "glyphs": glyphs}


def ints_from_hex(body: str) -> list[int]:
    return [int(token, 16) for token in HEX_RE.findall(body)]


def format_bytes(data: bytes, indent: str = "    ") -> str:
    if not data:
        return ""
    lines = []
    for i in range(0, len(data), 12):
        chunk = ", ".join(f"0x{b:02x}" for b in data[i:i + 12])
        lines.append(indent + chunk + ",")
    return "\n".join(lines)


def emit_header() -> str:
    externs = "\n".join(f"extern const lv_font_t ps_symbol_font_{size};" for size in SIZES)
    return f"""/*
 * Purpose: First-party symbol-only fallback fonts for LV_SYMBOL_* glyphs.
 * Ownership: Owns immutable fallback font descriptors and extracted glyph data.
 * Threading: Read-only static data; safe for concurrent glyph lookups.
 * Lifetime: Static lifetime; callers only borrow const font pointers.
 * Related: ui/ps_ui_m3.c, scripts/gen-symbol-fallback.py, third_party/lvgl
 */
#ifndef PS_UI_SYMBOL_FONTS_H
#define PS_UI_SYMBOL_FONTS_H

#include "lvgl.h"

{externs}

#endif
"""


def emit_c(fonts: dict[int, dict], codepoints: list[int]) -> str:
    min_cp = codepoints[0]
    max_cp = codepoints[-1]
    range_length = max_cp - min_cp + 1
    unicode_offsets = [cp - min_cp for cp in codepoints]
    if range_length > 0xFFFF:
        raise SystemExit("Symbol range exceeds uint16 range_length")

    parts: list[str] = [
        """/*
 * Purpose: Implements minimal symbol-only fallback fonts extracted from LVGL.
 * Ownership: Owns static glyph bitmaps, descriptors, cmaps, and font structs.
 * Threading: Read-only static data; font lookup is safe across threads.
 * Lifetime: Static lifetime for all font data and descriptors.
 * Related: ui/ps_ui_symbol_fonts.h, scripts/gen-symbol-fallback.py, third_party/lvgl
 */
#include "ui/ps_ui_symbol_fonts.h"

/* Glyph outlines originate from LVGL's MIT-licensed Montserrat/FontAwesome data. */
"""
    ]

    for size in SIZES:
        glyphs = fonts[size]["glyphs"]
        bitmap = bytearray()
        dsc_lines = ["    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},"]
        for glyph in glyphs:
            index = len(bitmap)
            bitmap.extend(glyph["data"])
            dsc_lines.append(
                f"    {{.bitmap_index = {index}, .adv_w = {glyph['adv_w']}, "
                f".box_w = {glyph['box_w']}, .box_h = {glyph['box_h']}, "
                f".ofs_x = {glyph['ofs_x']}, .ofs_y = {glyph['ofs_y']}}},"
            )
        parts.append(f"static const uint8_t glyph_bitmap_{size}[] = {{\n")
        parts.append(format_bytes(bytes(bitmap)))
        parts.append("\n};\n\n")
        parts.append(f"static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc_{size}[] = {{\n")
        parts.append("\n".join(dsc_lines))
        parts.append("\n};\n\n")

    ulist_lines = []
    for i in range(0, len(unicode_offsets), 12):
        chunk = ", ".join(f"0x{v:04x}" for v in unicode_offsets[i:i + 12])
        ulist_lines.append("    " + chunk + ",")
    parts.append("static const uint16_t unicode_list[] = {\n")
    parts.append("\n".join(ulist_lines))
    parts.append("\n};\n\n")

    for size in SIZES:
        metrics = fonts[size]["metrics"]
        parts.append(f"""static const lv_font_fmt_txt_cmap_t cmap_{size} = {{
    .range_start = {min_cp},
    .range_length = {range_length},
    .glyph_id_start = 1,
    .unicode_list = unicode_list,
    .glyph_id_ofs_list = NULL,
    .list_length = {len(unicode_offsets)},
    .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
}};

static const lv_font_fmt_txt_dsc_t font_dsc_{size} = {{
    .glyph_bitmap = glyph_bitmap_{size},
    .glyph_dsc = glyph_dsc_{size},
    .cmaps = &cmap_{size},
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0
}};

const lv_font_t ps_symbol_font_{size} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {metrics['line_height']},
    .base_line = {metrics['base_line']},
    .cap_height = {metrics['cap_height']},
    .x_height = {metrics['x_height']},
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .static_bitmap = 1,
    .dsc = &font_dsc_{size},
    .fallback = NULL,
    .user_data = NULL
}};

""")
    return "".join(parts)


def clang_format(text: str, filename: str) -> str:
    proc = subprocess.run(
        ["clang-format", f"-assume-filename={filename}"],
        input=text,
        text=True,
        capture_output=True,
        check=True,
    )
    return proc.stdout


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    requested = symbol_codepoints()
    fonts = {size: parse_source_font(size, requested) for size in SIZES}
    available = [glyph["cp"] for glyph in fonts[SIZES[0]]["glyphs"]]
    for size in SIZES:
        if [glyph["cp"] for glyph in fonts[size]["glyphs"]] != available:
            raise SystemExit(f"inconsistent glyph codepoints for size {size}")
    header = clang_format(emit_header(), str(OUT_H))
    source = clang_format(emit_c(fonts, available), str(OUT_C))
    if args.check:
        expected = ((OUT_H, header), (OUT_C, source))
        for path, content in expected:
            if not path.exists() or path.read_text(encoding="utf-8") != content:
                print(f"out of date: {path}", file=sys.stderr)
                return 1
        print(
            f"symbol fallback up to date: {len(available)} codepoints, "
            f"{len(SIZES)} sizes"
        )
        return 0
    OUT_H.write_text(header, encoding="utf-8")
    OUT_C.write_text(source, encoding="utf-8")
    print(f"wrote {OUT_H} and {OUT_C}: {len(available)} codepoints, {len(SIZES)} sizes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
