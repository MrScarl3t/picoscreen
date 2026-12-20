#!/usr/bin/env python3
"""Check PicoScreen's bounded-source and header contract conventions."""

from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
BANNED = re.compile(r"\b(strcpy|strcat|sprintf|strncpy|system|popen)\s*\(")
# Mask C comments and literals while preserving diagnostic line numbers.
NON_CODE = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' ''', re.S | re.X)
CONTRACT_FIELDS = ("Purpose", "Ownership", r"Thread(?:ing|/reentrancy)", r"(?:Allocation/)?[Ll]ifetime", "Related")
# Any future exception must name the exact file and document its reason here.
LINE_LIMIT_WAIVERS = {}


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


def main():
    failures = []
    for path in files(("src",), (".c", ".h", ".def")):
        text = NON_CODE.sub(mask, path.read_text(encoding="utf-8"))
        for match in BANNED.finditer(text):
            line = text.count("\n", 0, match.start()) + 1
            failures.append(f"{path.relative_to(ROOT)}:{line}: banned function {match.group(1)}")
    for path in files(("src", "libs/m3e/include"), (".h",)):
        if not has_contract(path.read_text(encoding="utf-8")):
            failures.append(f"{path.relative_to(ROOT)}:1: missing five-line header contract")
    for path in files(("src", "libs/m3e/src", "sim"), (".c",)):
        relative = path.relative_to(ROOT).as_posix()
        lines = len(path.read_text(encoding="utf-8").splitlines())
        if lines > 300 and relative not in LINE_LIMIT_WAIVERS:
            failures.append(f"{relative}: {lines} lines exceed 300-line limit")
    for failure in failures:
        print(failure, file=sys.stderr)
    if failures:
        return 1
    print("Source policy: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
