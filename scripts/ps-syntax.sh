#!/usr/bin/env python3
"""Fast per-file syntax check using the parent Release compile database.

Usage: scripts/ps-syntax.sh src/ui/screens/ps_home.c [more.c ...]

Reuses the exact include paths and defines from
$HOME/.cache/picoscreen-build/parent/compile_commands.json (configure the
parent build once with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON). Falls back to a
sibling file in the same directory for brand-new sources. Never links.
"""

import json
import os
import shlex
import subprocess
import sys

DB = os.path.expanduser("~/.cache/picoscreen-build/parent/compile_commands.json")


def die(message):
    print(message, file=sys.stderr)
    return 1


def main(argv):
    if not argv:
        return die(__doc__)
    try:
        with open(DB, encoding="utf-8") as handle:
            database = json.load(handle)
    except OSError:
        return die(f"missing {DB}; configure the parent build with "
                   "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON")

    by_dir = {}
    by_file = {}
    for entry in database:
        by_file[os.path.realpath(entry["file"])] = entry
        by_dir.setdefault(os.path.dirname(os.path.realpath(entry["file"])), entry)

    failures = 0
    for path in argv:
        target = os.path.realpath(path)
        entry = by_file.get(target) or by_dir.get(os.path.dirname(target))
        if entry is None:
            print(f"{path}: no compile flags found", file=sys.stderr)
            failures += 1
            continue

        raw = entry.get("command")
        args = shlex.split(raw) if raw else [entry["compiler"]] + entry["arguments"]
        rebuilt = []
        skip_next = False
        for arg in args:
            if skip_next:
                skip_next = False
                continue
            if arg in ("-o", "--output"):
                skip_next = True
                continue
            if arg.startswith("-o") and len(arg) > 2:
                continue
            if arg in ("-c", target, entry["file"]):
                continue
            rebuilt.append(arg)
        rebuilt[1:1] = ["-fsyntax-only"]
        rebuilt.append(target)

        result = subprocess.run(rebuilt, cwd=entry["directory"])
        if result.returncode != 0:
            failures += 1
            print(f"FAIL {path}", file=sys.stderr)
        else:
            print(f"ok   {path}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
