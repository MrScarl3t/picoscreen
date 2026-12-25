#!/usr/bin/env python3
"""Capture cropped reference PNGs from the PicoScreen HTML prototype.

Renders the prototype from the local Packet 07 archive or ``--html`` in
headless Chromium through Playwright, drives its dev hooks and
crops ``#picoscreen-root`` for every view/size/theme in the reference matrix.
Each crop is written as ``<view>-<w>x<h>-<mode>.png`` into
``.local/html-reference-captures/`` unless ``--out`` is set.

Usage (WSL, from the repo root)::

    source ~/.local/bin/picoscreen-capture-env
    ~/.local/venvs/playwright/bin/python scripts/capture-html-refs.py
    ~/.local/venvs/playwright/bin/python scripts/capture-html-refs.py --only home

Determinism: every capture opens a fresh browser context (empty localStorage),
seeds ``Math.random`` and pauses the page clock, so re-running the script
reproduces the same pixels.  Only the local ``file://`` document loads and
``http(s)`` requests are aborted, so the printer is never contacted.
"""

from __future__ import annotations

import argparse
import datetime
import json
import os
import re
import shutil
import struct
import sys
import tempfile
from pathlib import Path
from typing import NamedTuple

try:
    from playwright.sync_api import Browser, BrowserContext
    from playwright.sync_api import Error as PlaywrightError
    from playwright.sync_api import sync_playwright
except ImportError as exc:
    print(
        f"error: playwright is not installed for {sys.executable} ({exc})\n"
        "hint: run with ~/.local/venvs/playwright/bin/python",
        file=sys.stderr,
    )
    sys.exit(2)

REPO_ROOT = Path(__file__).resolve().parent.parent
ARCHIVE = REPO_ROOT / ".local" / "archive" / "packet-07" / "reference"
HTML_PATH = ARCHIVE / "html" / "PicoScreen_V1_Pre20_simple_temp-v2.html"
OUT_DIR = REPO_ROOT / ".local" / "html-reference-captures"
CHROME_ENV = "PICOSCREEN_CHROME"
CHROME_ENV_HINT = "source ~/.local/bin/picoscreen-capture-env"

VIEWPORT = {"width": 1700, "height": 1700}
FAKE_NOW = datetime.datetime(2026, 1, 1, 12, 0, 0, tzinfo=datetime.timezone.utc)
SETTLE_MS = 400
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
EXIT_MISMATCH, EXIT_ERROR = 1, 2


class View(NamedTuple):
    name: str
    nav: str
    printer: str
    modal_js: str | None = None


VIEWS = (
    View("home", "home", "idle"),
    View("temp-modal", "home", "idle", "openTempKeypadModal('toolhead', 0)"),
    View("print-files", "print", "idle"),
    View("print-active", "print", "printing"),
    View("console", "console", "idle"),
    View("system", "system", "idle"),
)

# (width, height, theme mode)
MATRIX = (
    (800, 480, "dark"),
    (800, 480, "light"),
    (532, 300, "dark"),
    (480, 320, "dark"),
    (480, 800, "dark"),
    (720, 720, "dark"),
)

# Same sequence on every load, so telemetry jitter can never leak into a crop.
SEED_RANDOM_JS = """
(() => {
  let a = 0x9e3779b9 >>> 0;
  Math.random = () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
})();
"""

DISMISS_OVERLAY_JS = """
() => {
  const overlay = document.getElementById('setup-wizard-overlay');
  if (!overlay) throw new Error('#setup-wizard-overlay not found');
  overlay.classList.add('hidden');
}
"""

STABILIZE_JS = """
() => {
  const style = document.createElement('style');
  style.textContent = `
    *, *::before, *::after { transition: none !important; animation: none !important; }
    #picoscreen-root { border-radius: 0 !important; }
  `;
  document.head.append(style);
}
"""

CHECK_JS = """
([nav, w, h, mode, wantModal]) => {
  const root = document.getElementById('picoscreen-root');
  const hidden = (id) => document.getElementById(id).classList.contains('hidden');
  return {
    sized: root.style.width === `${w}px` && root.style.height === `${h}px`,
    themed: root.dataset.theme === mode,
    viewShown: !hidden(`view-${nav}`),
    overlayHidden: hidden('setup-wizard-overlay'),
    modalOpen: !hidden('m3-modal-backdrop'),
    toastShown: !hidden('ui-toast'),
  };
}
"""

# Hidden probe element plus every distinct font stack the page can ask for.
FONT_STACKS_JS = """
() => {
  const probe = document.createElement('span');
  probe.id = 'font-probe';
  probe.textContent = 'PicoScreen illWm 0123';
  probe.style.cssText = 'position:absolute;visibility:hidden;white-space:nowrap;font-size:48px';
  document.body.append(probe);
  return [...new Set([...document.querySelectorAll('body *')].map((el) => getComputedStyle(el).fontFamily))];
}
"""

# Reading a box flushes layout, so the platform-font query sees the new stack.
SET_PROBE_FONT_JS = """
(stack) => {
  const probe = document.getElementById('font-probe');
  probe.style.fontFamily = stack;
  return probe.getBoundingClientRect().width;
}
"""

GENERIC_FONT_RE = re.compile(r"^(?:ui-)?(?:serif|sans-serif|monospace|system-ui|cursive|fantasy)$", re.I)


def requested_primary_font(stack: str) -> str | None:
    """Return the first concrete (non-generic) family requested by a CSS stack."""
    for family in re.split(r",\s*", stack):
        family = family.strip(" '\"")
        if family and not GENERIC_FONT_RE.match(family):
            return family
    return None


def font_substitution(stack: str, rendered: set[str]) -> str | None:
    """Return the missing primary family, ignoring unused fallbacks after a hit."""
    primary = requested_primary_font(stack)
    if primary is None or primary in rendered:
        return None
    return primary
NETWORK_RE = re.compile(r"^https?://")


class Row(NamedTuple):
    view: str
    w: int
    h: int
    mode: str
    name: str
    pixels: tuple[int, int] | None
    nbytes: int
    warning: str | None


class CaptureError(Exception):
    pass


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--only", default="", help="comma-separated view names (default: all)")
    parser.add_argument("--html", type=Path, default=HTML_PATH, help="reference HTML file")
    parser.add_argument("--out", type=Path, default=OUT_DIR, help="output directory")
    return parser.parse_args()


def select_views(only: str) -> tuple[View, ...]:
    wanted = [name.strip() for name in only.split(",") if name.strip()]
    unknown = [name for name in wanted if name not in {view.name for view in VIEWS}]
    if unknown:
        raise CaptureError(f"unknown view(s) {unknown}; choose from {[view.name for view in VIEWS]}")
    return tuple(view for view in VIEWS if not wanted or view.name in wanted)


def new_context(browser: Browser) -> BrowserContext:
    context = browser.new_context(
        viewport=VIEWPORT, device_scale_factor=1, locale="en-US", timezone_id="UTC"
    )
    context.route(NETWORK_RE, lambda route: route.abort())
    context.add_init_script(SEED_RANDOM_JS)
    return context


def file_name(view: View, w: int, h: int, mode: str) -> str:
    return f"{view.name}-{w}x{h}-{mode}.png"


def png_dimensions(data: bytes) -> tuple[int, int] | None:
    """Return (width, height) of a complete PNG blob, or None if it is not one."""
    complete = data[:8] == PNG_SIGNATURE and data[12:16] == b"IHDR" and data[-8:-4] == b"IEND"
    return struct.unpack(">II", data[16:24]) if complete else None


def state_steps(view: View, w: int, h: int, mode: str) -> list[tuple[str, str]]:
    q = json.dumps
    steps = [
        ("setScreenSize", f"setScreenSize({w}, {h})"),
        ("setThemeMode", f"setThemeMode({q(mode)})"),
        ("setPrinterState", f"setPrinterState({q(view.printer)})"),
        ("switchNav", f"switchNav({q(view.nav)})"),
    ]
    if view.modal_js:
        steps.append(("modal", view.modal_js))
    return steps


def capture_one(browser: Browser, html_url: str, view: View, w: int, h: int, mode: str, dest: Path) -> str | None:
    """Render one matrix cell into ``dest``; return a warning note or None."""
    context = new_context(browser)
    label = f"{view.name} {w}x{h} {mode}"
    try:
        page = context.new_page()
        page.set_default_timeout(30_000)
        page.clock.install(time=FAKE_NOW)
        page.clock.pause_at(FAKE_NOW + datetime.timedelta(seconds=1))
        page.goto(html_url, wait_until="load")
        page.evaluate(DISMISS_OVERLAY_JS)
        for step, expression in state_steps(view, w, h, mode):
            try:
                page.evaluate(f"() => {{ {expression} }}")
            except PlaywrightError as exc:
                raise CaptureError(f"{label}: hook '{step}' failed: {exc}") from exc
        page.evaluate("() => { document.getElementById('bezel-frame').style.transform = 'none'; }")
        page.evaluate(STABILIZE_JS)

        check = page.evaluate(CHECK_JS, [view.nav, w, h, mode, bool(view.modal_js)])
        expected = {
            "sized": True,
            "themed": True,
            "viewShown": True,
            "overlayHidden": True,
            "modalOpen": bool(view.modal_js),
        }
        wrong = [key for key, value in expected.items() if check[key] != value]
        if wrong:
            raise CaptureError(f"{label}: unexpected page state after hooks: {wrong} -> {check}")

        page.clock.run_for(SETTLE_MS)
        page.wait_for_timeout(SETTLE_MS)

        root = page.locator("#picoscreen-root")
        box = root.bounding_box()
        if not box or (round(box["width"]), round(box["height"])) != (w, h):
            raise CaptureError(f"{label}: #picoscreen-root box is {box}, expected {w}x{h}")
        root.screenshot(path=str(dest), animations="disabled", caret="hide", scale="css")
        return "toast visible" if check["toastShown"] else None
    finally:
        context.close()


def font_fallbacks(browser: Browser, html_url: str) -> str:
    """Describe the page's font families that the browser had to substitute."""
    context = new_context(browser)
    try:
        page = context.new_page()
        page.goto(html_url, wait_until="load")
        stacks = page.evaluate(FONT_STACKS_JS)
        cdp = context.new_cdp_session(page)
        cdp.send("DOM.enable")
        cdp.send("CSS.enable")
        document = cdp.send("DOM.getDocument", {"depth": 0})
        query = {"nodeId": document["root"]["nodeId"], "selector": "#font-probe"}
        probe = cdp.send("DOM.querySelector", query)["nodeId"]
        substituted: dict[str, set[str]] = {}
        for stack in stacks:
            page.evaluate(SET_PROBE_FONT_JS, stack)
            fonts = cdp.send("CSS.getPlatformFontsForNode", {"nodeId": probe})["fonts"]
            rendered = {font["familyName"] for font in fonts}
            primary = font_substitution(stack, rendered)
            if primary is not None:
                substituted.setdefault(", ".join(sorted(rendered)) or "?", set()).add(primary)
    finally:
        context.close()
    return "; ".join(f"{', '.join(sorted(wanted))} -> {used}" for used, wanted in sorted(substituted.items()))


def print_table(rows: list[Row]) -> None:
    print(f"{'view':<12}{'size':<10}{'mode':<7}{'file':<30}{'pixels':<10}{'bytes':>8}  status")
    for row in rows:
        if row.pixels is None:
            status = "INVALID PNG"
        elif row.pixels != (row.w, row.h):
            status = f"MISMATCH expected {row.w}x{row.h}"
        else:
            status = row.warning or "ok"
        pixels = f"{row.pixels[0]}x{row.pixels[1]}" if row.pixels else "-"
        print(
            f"{row.view:<12}{f'{row.w}x{row.h}':<10}{row.mode:<7}{row.name:<30}{pixels:<10}"
            f"{row.nbytes:>8}  {status}"
        )


def run(args: argparse.Namespace) -> int:
    views = select_views(args.only)
    html_url = args.html.resolve().as_uri()
    chrome = os.environ.get(CHROME_ENV)
    if not chrome:
        raise CaptureError(f"{CHROME_ENV} is not set; run: {CHROME_ENV_HINT}")
    if not args.html.is_file():
        raise CaptureError(f"reference HTML not found: {args.html}")
    if not Path(chrome).is_file():
        raise CaptureError(f"{CHROME_ENV} points to a missing file: {chrome}")

    out_dir = args.out.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    # Stage beside the target directory so a failed run never leaves a mixed set.
    staging = Path(tempfile.mkdtemp(prefix=".capture-", dir=out_dir))
    rows: list[Row] = []
    notes: list[str] = []
    try:
        with sync_playwright() as pw:
            browser = pw.chromium.launch(
                executable_path=chrome,
                args=[
                    "--no-sandbox",
                    "--disable-gpu",
                    "--disable-lcd-text",
                    "--force-color-profile=srgb",
                    "--font-render-hinting=none",
                    "--hide-scrollbars",
                ],
            )
            try:
                try:
                    fallbacks = font_fallbacks(browser, html_url)
                    if fallbacks:
                        notes.append(f"font fallback (requested -> rendered): {fallbacks}")
                except PlaywrightError as exc:
                    notes.append(f"font probe failed: {exc}")
                for view in views:
                    for w, h, mode in MATRIX:
                        name = file_name(view, w, h, mode)
                        warning = capture_one(browser, html_url, view, w, h, mode, staging / name)
                        data = (staging / name).read_bytes()
                        rows.append(Row(view.name, w, h, mode, name, png_dimensions(data), len(data), warning))
                        if warning:
                            notes.append(f"{view.name} {w}x{h} {mode}: {warning}")
            finally:
                browser.close()

        print_table(rows)
        for note in notes:
            print(f"note: {note}")
        failed = [row.name for row in rows if row.pixels != (row.w, row.h)]
        if failed:
            print(f"error: {len(failed)} of {len(rows)} crops mismatch: {failed}", file=sys.stderr)
            return EXIT_MISMATCH
        for name in sorted(row.name for row in rows):
            os.replace(staging / name, out_dir / name)
        print(f"{len(rows)}/{len(rows)} OK -> {out_dir}")
        return 0
    finally:
        shutil.rmtree(staging, ignore_errors=True)


def main() -> int:
    try:
        return run(parse_args())
    except (CaptureError, PlaywrightError, OSError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return EXIT_ERROR


if __name__ == "__main__":
    sys.exit(main())
