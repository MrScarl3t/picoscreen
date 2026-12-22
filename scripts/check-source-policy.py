#!/usr/bin/env python3
"""Check PicoScreen's bounded-source and header contract conventions."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BANNED = re.compile(r"\b(strcpy|strcat|sprintf|strncpy|system|popen)\s*\(")
DEPRECATED_LVGL = re.compile(r"\blv_obj_add_flag\s*\(")
SCREEN_STYLE_RULES = (
    (re.compile(r"\blv_obj_set_style_\w+\s*\("), "use a shared UI style helper"),
    (re.compile(r"\bps_ui_pad\s*\([^,;]+(?:\.|->)\s*card\s*,"),
     "use a standard card inset or the shared media card factory"),
    (re.compile(r"\bps_ui_flat_box\s*\("), "use a shared action, tab, or passive surface"),
)
# Mask C comments and literals while preserving diagnostic line numbers.
NON_CODE = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' ''', re.S | re.X)
CONTRACT_FIELDS = ("Purpose", "Ownership", r"Thread(?:ing|/reentrancy)", r"(?:Allocation/)?[Ll]ifetime", "Related")
# Any future exception must name the exact file and document its reason here.
LINE_LIMIT_WAIVERS = {}


# Address examples use loopback or one of the three documentation subnets.
DOCUMENTATION_NETS = {"192.0.2", "198.51.100", "203.0.113"}
LAN_ADDRESS = re.compile(r"(?<![\w.])192[.]168[.](?:\*|\d{1,3}[.](?:\*|\d{1,3}))(?!\w|[.]\d)")
PRINTER_OCTET = re.compile(r"(?<![\d.])[.](?:141|145|181)(?!\w|[.]\d)")
IPV4 = re.compile(r"(?<![\w.])((?:\d{1,3}[.]){3}\d{1,3})(?::(\d{1,5})(?!\d))?(?![\w.])")
LOCAL_ENDPOINT = re.compile(
    r"(?<![\w.-])(?:[\w-]+(?:[.][\w-]+)*[.](?:local|lan|home(?:[.]arpa)?)|"
    r"(?:printer|moonraker|k1[-_]?max|centauri(?:[-_]carbon)?|flashforge)[\w-]*)"
    r":\d{1,5}(?!\d)", re.IGNORECASE,
)
LOCAL_NUMBERS = {"141", "145", "181"}


def public_endpoint_violations(line):
    if LAN_ADDRESS.search(line) or PRINTER_OCTET.search(line):
        return True
    if LOCAL_ENDPOINT.search(line):
        return True
    for match in IPV4.finditer(line):
        address, port = match.groups()
        network, octet = address.rsplit(".", 1)
        if network in DOCUMENTATION_NETS or address == "127.0.0.1":
            continue
        if octet in LOCAL_NUMBERS:
            return True
        if port and (network.startswith(("10.", "169.254.", "127.")) or
                     (network.startswith("172.") and 16 <= int(network.split(".")[1]) <= 31)):
            return True
    return False


def tracked_public_files():
    raw_paths = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    for raw in raw_paths.split(b"\0"):
        if not raw:
            continue
        path = ROOT / os.fsdecode(raw)
        if path.is_file() and not path.is_symlink() and path.suffix.lower() not in {
                ".png", ".jpg", ".jpeg", ".gif", ".pdf", ".zip", ".wasm"}:
            yield path


def files(directories, suffixes):
    for directory in directories:
        for path in sorted((ROOT / directory).rglob("*")):
            if path.is_file() and path.suffix in suffixes:
                yield path


def mask(match):
    return "".join("\n" if c == "\n" else " " for c in match.group())


def has_contract(text):
    # Contracts are the first comment block, which may be one comment per
    # field or a single multiline block. Some fields wrap onto another line.
    comment = re.match(r"(?:/\*.*?\*/\s*)+", text, re.S)
    if not comment:
        return False
    lines = iter(comment.group().splitlines())
    for field in CONTRACT_FIELDS:
        pattern = r"\s*(?:/\*|\*)\s*" + field + r":\s*\S"
        if not any(re.match(pattern, line) for line in lines):
            return False
    return True


def check_public_text(paths):
    failures = []
    for path in paths:
        try:
            text = path.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue
        if "\0" in text:
            continue
        for line_num, line in enumerate(text.splitlines(), 1):
            if public_endpoint_violations(line):
                label = path.relative_to(ROOT) if path.is_relative_to(ROOT) else path.name
                failures.append(f"{label}:{line_num}: private printer address or endpoint")
    return failures


def check_source():
    failures = check_public_text(tracked_public_files())
    for path in files(("src", "libs/m3e/src"), (".c", ".h", ".def")):
        text = NON_CODE.sub(mask, path.read_text(encoding="utf-8"))
        relative = path.relative_to(ROOT).as_posix()
        if relative.startswith("src/"):
            for match in BANNED.finditer(text):
                line = text.count("\n", 0, match.start()) + 1
                failures.append(f"{relative}:{line}: banned function {match.group(1)}")
        for match in DEPRECATED_LVGL.finditer(text):
            line = text.count("\n", 0, match.start()) + 1
            failures.append(f"{relative}:{line}: use the dedicated LVGL flag setter")
        if relative.startswith("src/ui/screens/"):
            for pattern, message in SCREEN_STYLE_RULES:
                for match in pattern.finditer(text):
                    line = text.count("\n", 0, match.start()) + 1
                    failures.append(f"{relative}:{line}: {message}")
    for path in files(("src", "libs/m3e/include"), (".h",)):
        if not has_contract(path.read_text(encoding="utf-8")):
            failures.append(f"{path.relative_to(ROOT)}:1: missing five-line header contract")
    for path in files(("src", "libs/m3e/src", "sim"), (".c",)):
        relative = path.relative_to(ROOT).as_posix()
        lines = len(path.read_text(encoding="utf-8").splitlines())
        if lines > 300 and relative not in LINE_LIMIT_WAIVERS:
            failures.append(f"{relative}: {lines} lines exceed 300-line limit")
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--public-text", type=Path, nargs="+", help="check release notes or QA reports")
    args = parser.parse_args()
    failures = check_public_text(args.public_text) if args.public_text else check_source()
    for failure in failures:
        print(failure, file=sys.stderr)
    if failures:
        return 1
    print("Source policy: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
