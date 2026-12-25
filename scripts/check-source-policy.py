#!/usr/bin/env python3
"""Check PicoScreen's bounded-source and header contract conventions."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
M3_FACTORY_DIR = "third_party/m3_factory"
M3_FACTORY_PREFIX = M3_FACTORY_DIR + "/"
M3_LOCK_FILE = "third_party/m3_factory.sha256"
BANNED = re.compile(r"\b(strcpy|strcat|sprintf|vsprintf|strncpy|gets|system|popen)\s*\(")
DEPRECATED_LVGL = re.compile(r"\blv_obj_add_flag\s*\(")
UI_STYLE_RULES = (
    ("set_style", re.compile(r"\blv_obj_set_style_\w+\s*\("),
     "use a shared UI style helper", "code"),
    ("color_hex", re.compile(r"\blv_color_hex\s*\("),
     "use a shared UI color token", "code"),
    ("hex_0x", re.compile(r"\b0x[0-9A-Fa-f]{6}\b"),
     "use a shared UI color token", "code"),
    ("hex_str", re.compile(r"#[0-9A-Fa-f]{6}\b"),
     "use a shared UI color token", "commentless"),
    ("pad_card", re.compile(r"\bps_ui_pad\s*\([^,;]+(?:\.|->)\s*card\s*,"),
     "use a standard card inset or the shared media card factory", "code"),
    ("flat_box", re.compile(r"\bps_ui_flat_box\s*\("),
     "use a shared action, tab, or passive surface", "code"),
)
# Shrink-only legacy counts for raw style patterns in src/ui/ files that
# predate the all-of-src/ui rollout. Never raise a cap; shrink toward {}.
UI_STYLE_LEGACY_CAPS = {
    "src/ui/ps_overlay_aod.c": {"set_style": 12},
    "src/ui/ps_overlay_fault.c": {"set_style": 10},
    "src/ui/ps_overlay_lock.c": {"set_style": 19},
    "src/ui/ps_shell.c": {"set_style": 9},
    "src/ui/ps_shell_banners.c": {"set_style": 12},
    "src/ui/ps_shell_estop.c": {"set_style": 9},
    "src/ui/ps_ui_print_preview.c": {"set_style": 1},
    "src/ui/ps_ui_segments.c": {"set_style": 4, "flat_box": 1},
    "src/ui/ps_ui_tpl.c": {"set_style": 1, "pad_card": 2, "flat_box": 1},
    "src/ui/ps_ui_util.c": {"set_style": 36, "color_hex": 1},
    "src/ui/ps_ui_util.h": {"flat_box": 1},
    "src/ui/ps_usb_banner.c": {"flat_box": 1},
}
CORE_FORBIDDEN_INCLUDE = re.compile(
    r"(?:^|/)(?:lvgl\.h|sys/socket\.h|arpa/inet\.h|ps_net[^/]*|ps_ui[^/]*|ps_app[^/]*)")
UI_FORBIDDEN_INCLUDE = re.compile(
    r"(?:^|/)(?:sys/socket\.h|arpa/inet\.h|ps_net[^/]*|ps_wifi[^/]*)")
WIDGET_FORBIDDEN_INCLUDE = re.compile(
    r"(?:^|/)(?:sys/socket\.h|ps_net[^/]*|ps_cfg[^/]*|ps_app[^/]*|ps_wifi[^/]*)")
UPSTREAM_FORBIDDEN_INCLUDE = re.compile(r"(?:^|/)(?:ps_|m3e_)")
UI_FORBIDDEN_CALL = re.compile(r"\b(fork|execve|execvp|connect|socket|bind|listen)\s*\(")
# Shrink-only exceptions for pre-existing layer includes in src/ui screens.
UI_INCLUDE_LEGACY = frozenset({
    "src/ui/screens/ps_camera_dns.c",
    "src/ui/screens/ps_system_network.c",
    "src/ui/screens/ps_system_network_config.c",
    "src/ui/screens/ps_system_network_config.h",
})
# Mask C comments and literals while preserving diagnostic line numbers.
NON_CODE = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' ''', re.S | re.X)
COMMENT_OR_LITERAL = re.compile(
    r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|//[^\n]*|/\*.*?\*/''', re.S)
INCLUDE_LINE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]([^>"]+)[>"]', re.M)
CONTRACT_FIELDS = ("Purpose", "Ownership", r"Thread(?:ing|/reentrancy)", r"(?:Allocation/)?[Ll]ifetime", "Related")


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


def m3_lock_digest(path):
    # Hash LF-normalized bytes so the lock is stable on host mounts.
    return hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def m3_factory_files():
    root = ROOT / M3_FACTORY_DIR
    if not root.is_dir():
        return []
    result = []
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        relative = path.relative_to(ROOT).as_posix()
        if "__pycache__" in relative.split("/"):
            continue
        result.append((relative, path))
    return result


def read_m3_lock():
    lock = ROOT / M3_LOCK_FILE
    failures = []
    if not lock.is_file():
        return None, [f"{M3_LOCK_FILE}: missing lockfile"]
    entries = {}
    for number, line in enumerate(lock.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        parts = line.split()
        if len(parts) != 2 or not re.fullmatch(r"[0-9a-f]{64}", parts[0]):
            failures.append(f"{M3_LOCK_FILE}:{number}: malformed manifest line")
            continue
        digest, relative = parts
        if not relative.startswith(M3_FACTORY_PREFIX):
            failures.append(
                f"{M3_LOCK_FILE}:{number}: path outside {M3_FACTORY_DIR}/")
            continue
        if relative in entries:
            failures.append(f"{M3_LOCK_FILE}:{number}: duplicate entry {relative}")
            continue
        entries[relative] = digest
    return entries, failures


def check_m3_factory_lock():
    entries, failures = read_m3_lock()
    if entries is None:
        return failures
    actual = dict(m3_factory_files())
    for relative, path in sorted(actual.items()):
        expected = entries.get(relative)
        if expected is None:
            failures.append(
                f"{relative}: unexpected file missing from {M3_LOCK_FILE}")
        elif m3_lock_digest(path) != expected:
            failures.append(f"{relative}: sha256 mismatch against {M3_LOCK_FILE}")
    for relative in sorted(entries):
        if relative not in actual:
            failures.append(f"{relative}: missing file listed in {M3_LOCK_FILE}")
    return failures


def update_m3_lock():
    lock = ROOT / M3_LOCK_FILE
    header = []
    if lock.is_file():
        for line in lock.read_text(encoding="utf-8").splitlines():
            if line.startswith("#") or not line.strip():
                header.append(line)
            else:
                break
    while header and not header[-1].strip():
        header.pop()
    lines = list(header)
    if lines:
        lines.append("")
    entries = m3_factory_files()
    for relative, path in entries:
        lines.append(f"{m3_lock_digest(path)}  {relative}")
    lock.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    return len(entries)


def touches_m3_factory(paths):
    root = ROOT.resolve()
    for given in paths:
        candidate = (ROOT / given).resolve()
        try:
            relative = candidate.relative_to(root).as_posix()
        except ValueError:
            relative = str(given).replace("\\", "/")
        while relative.startswith("./"):
            relative = relative[2:]
        if relative.startswith(M3_FACTORY_PREFIX):
            return True
    return False


def mask(match):
    return "".join("\n" if c == "\n" else " " for c in match.group())


def strip_comments(text):
    def replace(match):
        token = match.group()
        return token if token[0] in ('"', "'") else mask(match)
    return COMMENT_OR_LITERAL.sub(replace, text)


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


def include_failures(text, relative, forbidden, reason):
    failures = []
    for match in INCLUDE_LINE.finditer(text):
        included = match.group(1)
        if forbidden.search(included):
            line = text.count("\n", 0, match.start()) + 1
            failures.append(f"{relative}:{line}: forbidden include {included} ({reason})")
    return failures


def ui_style_failures(relative, code, commentless):
    failures = []
    if relative.startswith(("src/ui/screens/", "src/ui/widgets/")):
        caps = {}
    else:
        caps = UI_STYLE_LEGACY_CAPS.get(relative, {})
    for key, pattern, message, source_kind in UI_STYLE_RULES:
        source = commentless if source_kind == "commentless" else code
        matches = list(pattern.finditer(source))
        cap = caps.get(key, 0)
        if len(matches) > cap:
            for match in matches[cap:]:
                line = source.count("\n", 0, match.start()) + 1
                detail = f" (exceeds legacy cap {cap})" if cap else ""
                failures.append(f"{relative}:{line}: {message}{detail}")
        elif cap and len(matches) < cap:
            print(f"note: {relative}: {key} count {len(matches)} below legacy cap {cap}; "
                  "shrink UI_STYLE_LEGACY_CAPS", file=sys.stderr)
    return failures


def check_source_file(path, relative):
    failures = []
    if path.suffix not in (".c", ".h", ".def"):
        return failures
    raw = path.read_text(encoding="utf-8")
    code = NON_CODE.sub(mask, raw)
    commentless = strip_comments(raw)
    if relative.startswith("third_party/m3_factory/"):
        return include_failures(commentless, relative, UPSTREAM_FORBIDDEN_INCLUDE,
                                "upstream m3_factory must not include PicoScreen code")
    if relative.startswith(("src/", "libs/m3e/src/")):
        if relative.startswith("src/"):
            for match in BANNED.finditer(code):
                line = code.count("\n", 0, match.start()) + 1
                failures.append(f"{relative}:{line}: banned function {match.group(1)}")
        for match in DEPRECATED_LVGL.finditer(code):
            line = code.count("\n", 0, match.start()) + 1
            failures.append(f"{relative}:{line}: use the dedicated LVGL flag setter")
    if relative.startswith("src/ui/") and path.suffix in (".c", ".h"):
        failures.extend(ui_style_failures(relative, code, commentless))
    if relative.startswith("src/core/"):
        failures.extend(include_failures(commentless, relative, CORE_FORBIDDEN_INCLUDE,
                                         "core must stay below UI and transport layers"))
    if relative.startswith("src/ui/"):
        if relative not in UI_INCLUDE_LEGACY:
            failures.extend(include_failures(commentless, relative, UI_FORBIDDEN_INCLUDE,
                                             "UI must not include transport or Wi-Fi code"))
        for match in UI_FORBIDDEN_CALL.finditer(code):
            line = code.count("\n", 0, match.start()) + 1
            failures.append(f"{relative}:{line}: forbidden UI network/process call {match.group(1)}")
    if relative.startswith("src/ui/widgets/"):
        failures.extend(include_failures(commentless, relative, WIDGET_FORBIDDEN_INCLUDE,
                                         "widgets must stay below app and config layers"))
    if path.suffix == ".h" and (relative.startswith("src/") or
                                relative.startswith("libs/m3e/include/")):
        if not has_contract(raw):
            failures.append(f"{relative}:1: missing five-line header contract")
    return failures


def check_files(paths):
    failures = []
    existing = []
    root = ROOT.resolve()
    for given in paths:
        candidate = (ROOT / given).resolve()
        try:
            relative = candidate.relative_to(root).as_posix()
        except ValueError:
            failures.append(f"{given}: missing or outside repository")
            continue
        if not candidate.is_file():
            failures.append(f"{given}: missing or outside repository")
            continue
        existing.append(candidate)
        failures.extend(check_public_text([candidate]))
        failures.extend(check_source_file(candidate, relative))
    return failures, existing


def c_function_lengths(path):
    raw = path.read_text(encoding="utf-8")
    code = NON_CODE.sub(mask, raw)
    results = []
    depth = 0
    pending_start = None
    pending_header = []
    stack = []
    for number, line in enumerate(code.splitlines(), 1):
        stripped = line.strip()
        if depth == 0 and pending_start is None:
            if not stripped or stripped.startswith("#"):
                continue
            pending_start = number
            pending_header = []
        if depth == 0 and pending_start is not None:
            pending_header.append(line)
        for char in line:
            if char == "{":
                if depth == 0:
                    name = None
                    header = " ".join(pending_header).split("{", 1)[0]
                    names = re.findall(r"([A-Za-z_]\w*)\s*\([^;{}]*\)", header)
                    if names and names[-1] not in {
                            "if", "for", "while", "switch", "else", "do"}:
                        name = names[-1]
                    stack.append((name, pending_start) if name else None)
                depth += 1
            elif char == "}":
                if depth > 0:
                    depth -= 1
                    if depth == 0:
                        entry = stack.pop() if stack else None
                        if entry and pending_start is not None:
                            name, start = entry
                            length = number - start + 1
                            if length > 120:
                                results.append((start, name, length))
                        pending_start = None
                        pending_header = []
            elif char == ";" and depth == 0:
                pending_start = None
                pending_header = []
    return results


def metric_warnings(paths):
    warnings = []
    for path in paths:
        relative = path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else path.name
        lines = len(path.read_text(encoding="utf-8").splitlines())
        if lines > 800:
            warnings.append(f"warning: {relative}: {lines} lines (> 800)")
        for start, name, length in c_function_lengths(path):
            warnings.append(f"warning: {relative}:{start}: function {name} is {length} lines (> 120)")
    return warnings


def check_source():
    failures = check_public_text(tracked_public_files())
    failures.extend(check_m3_factory_lock())
    paths = list(files(("src", "libs/m3e/src", "libs/m3e/include"), (".c", ".h", ".def")))
    paths.extend(files(("third_party/m3_factory",), (".c", ".h")))
    for path in paths:
        failures.extend(check_source_file(path, path.relative_to(ROOT).as_posix()))
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--public-text", type=Path, nargs="+",
                      help="check release notes or QA reports")
    mode.add_argument("--files", nargs="+", metavar="PATH",
                      help="check only the listed repo-relative files")
    mode.add_argument("--update-m3-lock", action="store_true",
                      help="re-vendor only (never automatic): regenerate hash "
                           f"entries in {M3_LOCK_FILE} preserving header comments")
    parser.add_argument("--warn-metrics", action="store_true",
                        help="warn on large C files and functions")
    args = parser.parse_args()
    metric_paths = []
    if args.update_m3_lock:
        count = update_m3_lock()
        print(f"Updated {M3_LOCK_FILE} ({count} files)")
        return 0
    if args.public_text:
        failures = check_public_text(args.public_text)
    elif args.files:
        failures, existing = check_files(args.files)
        if touches_m3_factory(args.files):
            failures.extend(check_m3_factory_lock())
        if args.warn_metrics:
            metric_paths = [path for path in existing if path.suffix == ".c"]
    else:
        failures = check_source()
        if args.warn_metrics:
            metric_paths = list(files(("src", "libs/m3e/src", "sim"), (".c",)))
    if args.warn_metrics:
        for warning in metric_warnings(metric_paths):
            print(warning, file=sys.stderr)
    for failure in failures:
        print(failure, file=sys.stderr)
    if failures:
        return 1
    print("Source policy: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
