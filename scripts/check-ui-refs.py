#!/usr/bin/env python3
"""Offline rendered-UI checks for PicoScreen.

Checks palette colors, navigation, modal geometry, and clipping in the
test_ui PPM captures from PS_UI_RENDER_DIR, plus the screen-source rules.
Pass --html PATH to also check an archived HTML prototype. Pass --tier to
match the rendered build tier's navigation item count (ultra-eco/eco have
five items; balanced and above have six).
"""

import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDER = os.environ.get("PS_UI_RENDER_DIR", "/tmp/picoscreen-uiref")

DARK = {
    "surface": (0x10, 0x10, 0x18),
    "surface_low": (0x18, 0x18, 0x20),
    "container": (0x18, 0x1C, 0x20),
    "high": (0x28, 0x28, 0x28),
    "primary": (0xA8, 0xC4, 0xF8),
    "primary_container": (0x00, 0x40, 0x90),
    "error": (0xF8, 0xB4, 0xA8),
}

FAILS = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + ((" - " + detail) if detail and not ok else ""))
    if not ok:
        FAILS.append(name)


def read_ppm(path):
    with open(path, "rb") as fh:
        data = fh.read()
    if not data.startswith(b"P6"):
        raise ValueError("not P6: " + path)
    fields, pos = [], 2
    while len(fields) < 3:
        while data[pos : pos + 1].isspace():
            pos += 1
        if data[pos : pos + 1] == b"#":
            while data[pos : pos + 1] not in (b"\n", b""):
                pos += 1
            continue
        start = pos
        while not data[pos : pos + 1].isspace():
            pos += 1
        fields.append(int(data[start:pos]))
    pos += 1
    width, height, _ = fields
    px = data[pos : pos + width * height * 3]
    return width, height, px


def pixel(img, x, y):
    w, _, px = img
    o = (y * w + x) * 3
    return px[o], px[o + 1], px[o + 2]


def near(a, b, tol=18):
    return all(abs(a[i] - b[i]) <= tol for i in range(3))


def hexliteral(color):
    return "#%02X%02X%02X" % color


def load(name):
    path = os.path.join(RENDER, name + ".ppm")
    if not os.path.exists(path):
        return None
    return read_ppm(path)


def palette_checks():
    from collections import Counter

    ok = True
    img = load("home-532x300")
    if img is None:
        check("palette.render", False, "missing home-532x300.ppm in " + RENDER)
        return
    w, h, _ = img
    counts = Counter()
    for y in range(0, h, 2):
        for x in range(0, w, 2):
            counts[pixel(img, x, y)] += 1
    top = counts.most_common(6)
    for role in ("surface", "surface_low", "container"):
        target = DARK[role]
        found = any(near(color, target, 10) for color, _ in top)
        check("palette." + role, found)
        ok = ok and found
    imgs = [img] + [m for m in (load("temp-modal-532x300"),) if m is not None]
    high = any(
        near(pixel(m, x, y), DARK["high"], 10)
        for m in imgs
        for y in range(0, m[1], 2)
        for x in range(0, m[0], 2)
    )
    check("palette.high", high)
    # Chrome primaries: selected nav pill and E-STOP red must be present.
    prim = sum(1 for color, _ in counts.items() if near(color, DARK["primary_container"], 10))
    err = sum(1 for color, _ in counts.items() if near(color, DARK["error"], 12))
    check("palette.primary_container", prim > 0)
    check("palette.error_estop", err > 0)


def html_checks(path):
    with open(path, encoding="utf-8") as fh:
        html = fh.read()
    for token in ("3b82f6", "hsl(", "surfacecontainer", "surfacehigh", "#ef4444"):
        check("html.token " + token, token in html.lower())
    for section in ("view-home", "view-print", "view-console", "view-system"):
        check("html.section " + section, 'id="' + section + '"' in html)
    check("html.nav.estop", "E-STOP" in html)
    check("html.tempdialog.presets", html.count("temp-preset") >= 6)


def nav_checks(tier="balanced"):
    img = load("home-532x300")
    if img is None:
        check("nav.render", False, "missing home-532x300.ppm")
        return
    w, h, _ = img
    rail = 74
    for x in range(1, rail + 24):
        surf_rows = sum(1 for y in range(h) if near(pixel(img, x, y), DARK["surface"], 4))
        if surf_rows >= h // 2:
            rail = x
            break
    # Group rows containing any lit pixel inside the rail interior; the UI-04
    # non-compact rail has small icon/label gaps within each item at 78% scale.
    rows = []
    for y in range(h):
        lit = any(not near(pixel(img, x, y), DARK["surface_low"], 12)
                  for x in range(4, max(5, rail - 2)))
        rows.append(lit)
    runs = []
    start = None
    last = None
    for y, lit in enumerate(rows):
        if lit:
            if start is None:
                start = y
            last = y
        elif start is not None and y - last > 6:
            runs.append((start, last))
            start = None
    if start is not None:
        runs.append((start, last))
    min_items = 5 if tier in ("ultra-eco", "eco") else 6
    check("nav.item_count", len(runs) >= min_items,
          "clusters=%d required=%d" % (len(runs), min_items))
    # E-STOP must be fully inside the frame (M3 error pill near the bottom).
    red = [y for y in range(h) if near(pixel(img, max(4, rail // 2), y), DARK["error"], 30)]
    check("nav.estop_visible", bool(red) and red[-1] < h - 2)


def bounds_checks():
    for name in ("home-532x300", "home-800x480", "print-files-532x300",
                 "console-532x300", "system-532x300"):
        img = load(name)
        if img is None:
            check("bounds." + name, False, "missing render")
            continue
        w, h, _ = img
        edge = [pixel(img, w - 1, h // 2), pixel(img, w // 2, h - 1)]
        ok = all(near(c, DARK["surface"], 26) or near(c, DARK["surface_low"], 26) for c in edge)
        check("bounds." + name, ok)


def modal_checks():
    img = load("temp-modal-532x300")
    if img is None:
        check("modal.render", False, "missing temp-modal-532x300.ppm")
        return
    w, h, _ = img
    # Use the dialog's vertical shadow/border columns so underlying cards
    # showing through the translucent scrim do not inflate the width.
    span = max(1, h - 80)
    border = [
        x for x in range(w)
        if sum(
            1 for y in range(40, h - 40)
            if sum(pixel(img, x, y)) <= 0x40 and not near(pixel(img, x, y), DARK["surface"], 2)
        ) * 10 >= span * 6
    ]
    left = [x for x in border if x < w // 2]
    right = [x for x in border if x > w // 2]
    if left and right:
        xs = [left[-1], right[0]]
    else:
        row = h // 2
        xs = [x for x in range(w) if near(pixel(img, x, row), DARK["container"], 12)]
    check("modal.width", bool(xs) and 240 <= (xs[-1] - xs[0]) <= 500,
          "width=%d" % ((xs[-1] - xs[0]) if xs else 0))
    check("modal.inside", bool(xs) and xs[0] > 2 and xs[-1] < w - 3)
    # Heaters and presets produce several distinct card colors.
    colors = {pixel(img, x, y) for x in range(w // 3, 2 * w // 3, 3)
              for y in range(h // 3, 2 * h // 3, 3)}
    check("modal.controls", len(colors) >= 6, "colors=%d" % len(colors))


def source_rules():
    screens = os.path.join(ROOT, "src/ui/screens")
    raw_style, hexes, tofu = [], [], []
    for name in sorted(os.listdir(screens)):
        if not name.endswith(".c"):
            continue
        path = os.path.join(screens, name)
        with open(path, encoding="utf-8") as fh:
            lines = fh.readlines()
        for no, line in enumerate(lines, 1):
            if "lv_obj_set_style_" in line:
                raw_style.append("%s:%d" % (name, no))
            if re.search(r"0x[0-9A-Fa-f]{6}", line):
                hexes.append("%s:%d" % (name, no))
            if any(ord(ch) > 0x7F and ord(ch) not in (0xB0, 0x2022) for ch in line):
                tofu.append("%s:%d" % (name, no))
    check("rules.no_raw_style", not raw_style, ",".join(raw_style[:3]))
    check("rules.no_hex_literals", not hexes, ",".join(hexes[:3]))
    check("rules.no_tofu_glyphs", not tofu, ",".join(tofu[:4]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--html", help="also check an archived HTML prototype")
    parser.add_argument("--tier", default="balanced",
                        choices=("ultra-eco", "eco", "balanced", "pro", "full", "full-custom"),
                        help="build tier whose rendered navigation is expected")
    args = parser.parse_args()
    if not os.path.isdir(RENDER):
        print("FAIL render.dir missing " + RENDER)
        return 1
    if args.html:
        try:
            html_checks(args.html)
        except (OSError, UnicodeError) as exc:
            check("html.file", False, str(exc))
    palette_checks()
    nav_checks(args.tier)
    bounds_checks()
    modal_checks()
    source_rules()
    print("RESULT: %d failed" % len(FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
