#!/usr/bin/env python3
"""Stitch labeled HTML-reference vs LVGL side-by-side comparison sheets.

Pure stdlib: decodes 8-bit RGB/RGBA PNGs (filters 0-4), composites a 5x7 label
header, and writes uncompressed-filter PNGs. No PIL/ImageMagick required.
"""
import argparse
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF_DIR = os.path.join(ROOT, "docs", "reference", "screenshots")
LVGL_DIR = os.path.join(ROOT, "docs", "reference", "visual-diff", "m2b", "lvgl")
DEFAULT_OUT_DIR = os.path.join(ROOT, ".local", "visual-diff", "m2b")

FONT = {
    " ": ["00000"] * 7,
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01111"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
}


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG: " + path)
    pos, width, height, ctype, idat = 8, 0, 0, 0, b""
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        ctype_name = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        if ctype_name == b"IHDR":
            width, height, depth, ctype = struct.unpack(">IIBB", chunk[:10])
            if depth != 8 or ctype not in (2, 6):
                raise ValueError("unsupported PNG format in " + path)
        elif ctype_name == b"IDAT":
            idat += chunk
        pos += 12 + length
    raw = zlib.decompress(idat)
    bpp = 3 if ctype == 2 else 4
    stride = width * bpp
    out = bytearray(width * height * 3)
    prev = bytearray(stride)
    src = 0
    for y in range(height):
        f = raw[src]
        line = bytearray(raw[src + 1:src + 1 + stride])
        src += 1 + stride
        for i in range(stride):
            left = line[i - bpp] if i >= bpp else 0
            up = prev[i]
            ul = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + left) & 0xFF
            elif f == 2:
                line[i] = (line[i] + up) & 0xFF
            elif f == 3:
                line[i] = (line[i] + ((left + up) >> 1)) & 0xFF
            elif f == 4:
                line[i] = (line[i] + paeth(left, up, ul)) & 0xFF
        dst = y * width * 3
        for x in range(width):
            s = x * bpp
            d = dst + x * 3
            out[d:d + 3] = line[s:s + 3]
        prev = line
    return width, height, out


def write_png(path, width, height, rgb):
    raw = bytearray()
    stride = width * 3
    for y in range(height):
        raw.append(0)
        raw.extend(rgb[y * stride:(y + 1) * stride])

    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload +
                struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 6)))
        f.write(chunk(b"IEND", b""))


def draw_text(canvas, width, x0, y0, text, color, scale=2):
    x = x0
    for ch in text.upper():
        glyph = FONT.get(ch, FONT[" "])
        for gy, row in enumerate(glyph):
            for gx, bit in enumerate(row):
                if bit == "1":
                    for sy in range(scale):
                        for sx in range(scale):
                            px = x + gx * scale + sx
                            py = y0 + gy * scale + sy
                            if 0 <= px < width:
                                off = (py * width + px) * 3
                                canvas[off:off + 3] = bytes(color)
        x += 6 * scale


def build(name, ref_path, lvgl_path, out_path):
    w1, h1, left = read_png(ref_path)
    w2, h2, right = read_png(lvgl_path)
    if (w1, h1) != (w2, h2):
        raise ValueError(f"size mismatch for {name}: {w1}x{h1} vs {w2}x{h2}")
    header = 30
    gap = 8
    width = w1 * 2 + gap
    height = h1 + header
    canvas = bytearray(b"\x12\x12\x16" * (width * height))
    draw_text(canvas, width, 10, 8, "HTML REFERENCE", (232, 234, 237), 2)
    draw_text(canvas, width, w1 + gap + 10, 8, "LVGL ACTUAL", (232, 234, 237), 2)
    for y in range(h1):
        s = y * w1 * 3
        d = (y + header) * width * 3
        canvas[d:d + w1 * 3] = left[s:s + w1 * 3]
        d2 = d + w1 * 3 + gap * 3
        canvas[d2:d2 + w1 * 3] = right[s:s + w1 * 3]
    write_png(out_path, width, height, canvas)
    return width, height


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output-dir",
        default=DEFAULT_OUT_DIR,
        help="directory for generated sheets (default: %(default)s)",
    )
    args = parser.parse_args(argv)
    out_dir = os.path.abspath(args.output_dir)
    os.makedirs(out_dir, exist_ok=True)
    made = 0
    for name in sorted(os.listdir(REF_DIR)):
        if not name.endswith(".png"):
            continue
        ref_path = os.path.join(REF_DIR, name)
        lvgl_path = os.path.join(LVGL_DIR, name)
        if not os.path.exists(lvgl_path):
            print("missing LVGL snapshot:", name)
            continue
        out_path = os.path.join(out_dir, name.replace(".png", "-diff.png"))
        try:
            w, h = build(name, ref_path, lvgl_path, out_path)
            made += 1
            print(f"{os.path.basename(out_path)} {w}x{h}")
        except ValueError as exc:
            print("skip:", exc)
    print(f"wrote {made} comparison sheets to {out_dir}")
    return 0 if made else 1


if __name__ == "__main__":
    sys.exit(main())
