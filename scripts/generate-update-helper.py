#!/usr/bin/env python3
"""Render the detached updater with policy lock names from the settings registry."""

import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ENTRY = re.compile(r'^\s*X\(((?:"(?:\\.|[^"\\])*"|[^")])*)\)', re.MULTILINE)
STRING = re.compile(r'"([^"]*)"')
KEY = re.compile(r"[a-z][a-z0-9_]*")
PLACEHOLDER = "POLICY_LOCK_TOKENS = frozenset()"


def registry_tokens(block, setting_rows):
    rows = ENTRY.findall(block)
    if not rows or len(rows) != len(re.findall(r"^\s*X\(", block, re.MULTILINE)):
        raise ValueError("invalid settings registry entries")
    for row in rows:
        fields = STRING.findall(row)
        if setting_rows:
            key, _, section, alias = fields
        else:
            key, section = fields
            alias = ""
        names = (key, alias) if alias else (key,)
        if not all(KEY.fullmatch(part) for part in (section, *names)):
            raise ValueError("invalid policy lock name")
        for name in names:
            yield name.encode("ascii")
            yield f"{section}.{name}".encode("ascii")
            if not setting_rows:
                yield f"modules.{name}".encode("ascii")


def main():
    registry = (ROOT / "src/config/settings.def").read_text(encoding="utf-8")
    settings, modules = registry.split("#define PS_MODULES(X)", 1)
    tokens = sorted(set(registry_tokens(settings, True)) | set(registry_tokens(modules, False)))
    template = (ROOT / "packaging/picoscreen-self-update.sh").read_text(encoding="utf-8")
    if template.count(PLACEHOLDER) != 1:
        raise ValueError("self-update helper is missing its policy lock placeholder")
    registry_literal = "\n".join(f"    {token!r}," for token in tokens)
    sys.stdout.write(
        template.replace(PLACEHOLDER, f"POLICY_LOCK_TOKENS = frozenset((\n{registry_literal}\n))")
    )


if __name__ == "__main__":
    main()
