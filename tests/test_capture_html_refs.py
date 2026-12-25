#!/usr/bin/env python3
"""Offline fixture checks for capture-html-refs font substitution reporting."""
import runpy
import sys
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def load_module():
    """Load the capture script without requiring the Playwright wheel."""
    playwright = types.ModuleType("playwright")
    sync_api = types.ModuleType("playwright.sync_api")

    class Browser:
        pass

    class BrowserContext:
        pass

    class PlaywrightError(Exception):
        pass

    sync_api.Browser = Browser
    sync_api.BrowserContext = BrowserContext
    sync_api.Error = PlaywrightError
    sync_api.sync_playwright = lambda: None
    playwright.sync_api = sync_api
    previous = {name: sys.modules.get(name) for name in ("playwright", "playwright.sync_api")}
    sys.modules["playwright"] = playwright
    sys.modules["playwright.sync_api"] = sync_api
    try:
        return runpy.run_path(str(ROOT / "scripts/capture-html-refs.py"))
    finally:
        for name, value in previous.items():
            if value is None:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = value


def test_font_substitution():
    module = load_module()
    substitution = module["font_substitution"]
    primary = module["requested_primary_font"]
    stack = '"Inter", Roboto, system-ui, sans-serif'
    assert primary(stack) == "Inter"
    assert substitution(stack, {"Inter"}) is None
    assert substitution(stack, {"DejaVu Sans"}) == "Inter"
    assert substitution('system-ui, sans-serif', {"DejaVu Sans"}) is None
    assert primary("'Roboto Mono', monospace") == "Roboto Mono"
    assert substitution("", set()) is None
    assert substitution('"" , sans-serif', set()) is None


if __name__ == "__main__":
    test_font_substitution()
    print("ok - font substitutions only report missing primary families")
