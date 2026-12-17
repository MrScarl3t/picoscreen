#!/usr/bin/env python3
"""Generate a deterministic, timestamp-free CycloneDX SBOM for PicoScreen.

The output is byte-stable for a given version: no timestamps, random serial
numbers, absolute paths, or environment-specific values are included.
"""

import argparse
import json
import os
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_VERSION_FILE = ROOT / "CMakeLists.txt"


def project_version():
    text = DEFAULT_VERSION_FILE.read_text(encoding="utf-8")
    match = re.search(r"^project\([^)]*\bVERSION\s+([0-9]+(?:\.[0-9]+)*)", text, re.MULTILINE)
    if not match:
        raise RuntimeError("cannot determine project version from CMakeLists.txt")
    return match.group(1)


def license_object(name=None, spdx_id=None):
    if spdx_id:
        return {"license": {"id": spdx_id}}
    return {"license": {"name": name}}


def build_sbom(version):
    return {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "version": 1,
        "metadata": {
            "component": {
                "type": "application",
                "bom-ref": "picoscreen",
                "name": "PicoScreen",
                "version": version,
                "licenses": [license_object(name="PicoScreen Source-Available License")],
                "description": "Local Klipper/Moonraker touchscreen UI",
            }
        },
        "components": [
            {
                "type": "library",
                "bom-ref": "lvgl",
                "name": "LVGL",
                "version": "9.6.0",
                "licenses": [license_object(spdx_id="MIT")],
                "description": "Light and Versatile Graphics Library",
            },
            {
                "type": "library",
                "bom-ref": "yyjson",
                "name": "yyjson",
                "version": "0.12.0",
                "licenses": [license_object(spdx_id="MIT")],
                "description": "Fast JSON library",
            },
            {
                "type": "library",
                "bom-ref": "musl",
                "name": "musl",
                "version": "toolchain-provided",
                "licenses": [license_object(spdx_id="MIT")],
                "description": "musl libc statically linked by zig cc musl targets",
            },
        ],
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--version",
        default=os.environ.get("PS_PKG_VERSION") or project_version(),
        help="PicoScreen release version (default: CMake project version)",
    )
    parser.add_argument(
        "--output",
        "-o",
        help="write SBOM to this path instead of stdout",
    )
    args = parser.parse_args(argv)

    version = args.version.strip()
    if not version:
        parser.error("version must not be empty")

    payload = json.dumps(build_sbom(version), indent=2, sort_keys=True) + "\n"
    if args.output:
        path = pathlib.Path(args.output)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(payload.encode("utf-8"))
    else:
        sys.stdout.write(payload)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
