#!/usr/bin/env python3
"""Extract planar outer-extrusion paths from the bundled Cura 5.0.0 Benchy slice."""
import json
import re
import sys
from pathlib import Path


def extract(lines):
    axes = dict.fromkeys("XYZE", 0.0)
    layers = []
    layer = None
    path = None
    outer = False
    for line in lines:
        if line.startswith(";LAYER:"):
            layer = {"z": 0, "paths": []}
            layers.append(layer)
            path = None
            outer = False
        if line.startswith(";TYPE:"):
            outer = line.strip() == ";TYPE:WALL-OUTER"
            path = None
        command = line.partition(";")[0].split()
        if not command or command[0] not in ("G0", "G1", "G92"):
            continue
        move, *params = command
        prev = axes.copy()
        for value in params:
            if re.fullmatch(r"[XYZE]-?(?:\d+(?:\.\d*)?|\.\d+)", value):
                axes[value[0]] = float(value[1:])
        if (layer is not None and outer and move == "G1" and axes["E"] > prev["E"]
                and (axes["X"], axes["Y"]) != (prev["X"], prev["Y"])):
            layer["z"] = axes["Z"]
            if path is None:
                path = [prev["X"], prev["Y"]]
                layer["paths"].append(path)
            path.extend((axes["X"], axes["Y"]))
        elif move != "G1" or (axes["X"], axes["Y"]) != (prev["X"], prev["Y"]):
            path = None
    return [layer for layer in layers if layer["paths"]]


if __name__ == "__main__":
    src, dst = map(Path, sys.argv[1:])
    with src.open(encoding="utf-8") as gcode:
        layers = extract(gcode)
    if not layers:
        raise SystemExit("no Cura outer wall toolpaths found")
    dst.write_text("[\n" + ",\n".join(json.dumps(layer, separators=(",", ":"))
                                    for layer in layers) + "\n]\n", encoding="utf-8")
