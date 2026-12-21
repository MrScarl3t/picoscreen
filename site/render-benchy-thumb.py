#!/usr/bin/env python3
"""Render the existing outer-wall slice as a transparent native web thumbnail."""
import json
import math
import struct
import sys
import zlib
from pathlib import Path

SIZE = 128
SCALE = 2
SIDE = SIZE * SCALE


def project(x, y, z):
    return x * .88 - y * .47, x * .26 + y * .39 - z * .86


def render(layers):
    points = [project(x, y, layer["z"]) for layer in layers
              for path in layer["paths"] for x, y in zip(path[::2], path[1::2])]
    min_x, max_x = min(p[0] for p in points), max(p[0] for p in points)
    min_y, max_y = min(p[1] for p in points), max(p[1] for p in points)
    factor = (SIDE - 16) / max(max_x - min_x, max_y - min_y)
    cx, cy = (min_x + max_x) / 2, (min_y + max_y) / 2
    depth = [-math.inf] * (SIDE * SIDE)
    rgb = [(0, 0, 0)] * (SIDE * SIDE)

    def locate(x, y, z):
        px, py = project(x, y, z)
        return (px - cx) * factor + SIDE / 2, (py - cy) * factor + SIDE / 2

    for layer in layers:
        z = layer["z"]
        for path in layer["paths"]:
            pairs = list(zip(path[::2], path[1::2]))
            for (x1, y1), (x2, y2) in zip(pairs, pairs[1:]):
                a, b = locate(x1, y1, z), locate(x2, y2, z)
                length = math.hypot(x2 - x1, y2 - y1)
                if length == 0:
                    continue
                # Directional lighting on the sliced wall and a mild vertical highlight.
                light = abs((y2 - y1) * .8 - (x2 - x1) * .6) / length
                shade = .47 + .38 * light + .15 * z / layers[-1]["z"]
                color = tuple(round(v * shade) for v in (198, 169, 255))
                count = max(1, math.ceil(math.dist(a, b) * 2))
                for i in range(count + 1):
                    t = i / count
                    x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                    d = (x1 + (x2 - x1) * t) * .41 + (y1 + (y2 - y1) * t) * .64 + z * .48
                    for py in range(round(y) - 1, round(y) + 2):
                        for px in range(round(x) - 1, round(x) + 2):
                            if 0 <= px < SIDE and 0 <= py < SIDE and (px-x)**2 + (py-y)**2 <= 2.8:
                                index = py * SIDE + px
                                if d >= depth[index]:
                                    depth[index] = d
                                    rgb[index] = color
    raw = bytearray()
    for y in range(SIZE):
        raw.append(0)
        for x in range(SIZE):
            indices = [(y*SCALE + dy)*SIDE + x*SCALE + dx
                       for dy in range(SCALE) for dx in range(SCALE)]
            visible = [rgb[i] for i in indices if depth[i] > -math.inf]
            raw.extend([round(sum(p[c] for p in visible) / len(visible)) if visible else 0
                        for c in range(3)])
            raw.append(round(255 * len(visible) / len(indices)))
    return raw


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def main():
    layers = json.loads(Path(sys.argv[1]).read_text())
    raw = render(layers)
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    output = Path(sys.argv[2])
    output.parent.mkdir(parents=True, exist_ok=True)
    lines = ["/* Generated from the outer-wall Benchy slice. */"]
    for i in range(0, len(png), 12):
        lines.append("    " + ", ".join(f"0x{v:02x}" for v in png[i:i+12]) + ",")
    output.write_text("\n".join(lines) + "\n")
    if len(sys.argv) > 3:
        Path(sys.argv[3]).write_bytes(png)


if __name__ == "__main__":
    main()
