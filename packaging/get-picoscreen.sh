#!/bin/sh
# Fetch a channel manifest and install its verified bundle. POSIX sh entrypoint.
set -eu

case ${1:-} in
    -h|--help)
        printf '%s\n' 'Usage: get-picoscreen.sh --yes [--channel stable|beta|nightly]' \
            '  [--tier ultra-eco|eco|balanced|pro|full|full-custom] [--prefix DIR]' \
            '  [--isa armv7|aarch64|mipsel|x86_64] [--board centauri-carbon-2|k1-max|generic]' \
            '  [--moonraker-port PORT] (used when seeding a new configuration)' \
            '  [--oem-disable-dev] [--oem-hide-cfg] [--oem-policy FILE]' \
            '  [--with-moonraker-updater --moonraker-config FILE --prefix DIR]' \
            '  [--moonraker-restart manual|systemd] (default: manual)' \
            '  Moonraker registration requires published releases with verified fixed ZIP aliases.' \
            '  [--allow-unknown-installed] (confirm upgrades of unknown builds)' \
            '  Requires curl and Python 3.8 or later. Defaults to stable.'
        exit 0
        ;;
esac
for dependency in curl python3 uname; do
    command -v "$dependency" >/dev/null 2>&1 || {
        printf 'get-picoscreen.sh: %s is required\n' "$dependency" >&2
        exit 1
    }
done
machine=$(uname -m)
exec python3 -I - "$machine" "$@" <<'PY'
import argparse
import datetime
import gzip
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
from urllib.parse import urlsplit


BASE = "https://mrscarl3t.github.io/picoscreen/channels/"
ISAS = ("armv7", "aarch64", "mipsel", "x86_64")
TIERS = ("ultra-eco", "eco", "balanced", "pro", "full", "full-custom")
BOARDS = ("centauri-carbon-2", "k1-max", "generic")
MAX_ARCHIVE = 64 * 1024 * 1024
MAX_TREE = 128 * 1024 * 1024
VERSION = r"(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2}"
COMMIT = r"[0-9a-f]{40}"
DIGEST = r"[0-9a-f]{64}"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def download(url, destination, limit, confirmed_ms=None):
    remaining = 120.0
    if confirmed_ms is not None:
        remaining = (confirmed_ms + 60_000 - time.monotonic_ns() // 1_000_000) / 1000
        require(0 < remaining <= 60, "update confirmation expired or invalid")
    header = ["curl", "-q", "--fail", "--silent", "--show-error", "--location", "--globoff",
              "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "5",
              "--connect-timeout", "10", "--max-time", str(remaining),
              "--max-filesize", str(limit), "--", url]
    with subprocess.Popen(header, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE) as curl:
        try:
            total = 0
            with destination.open("xb") as target:
                while True:
                    chunk = curl.stdout.read(65536)
                    if not chunk:
                        break
                    total += len(chunk)
                    require(total <= limit, "download exceeded size limit")
                    target.write(chunk)
            require(curl.wait() == 0, "download failed")
        except BaseException:
            curl.kill()
            raise


def unique_pairs(items):
    result = {}
    for key, value in items:
        require(key not in result, "duplicate JSON key")
        result[key] = value
    return result


def invalid_constant(_value):
    raise ValueError("invalid JSON numeric constant")


def https_url(value):
    require(isinstance(value, str) and re.fullmatch(r"[!-~]{1,2048}", value)
            and "\\" not in value, "invalid HTTPS URL")
    parsed = urlsplit(value)
    require(parsed.scheme == "https" and parsed.hostname and parsed.username is None
            and parsed.password is None and not parsed.fragment, "invalid HTTPS URL")
    require(parsed.port != 0, "invalid HTTPS port")
    return parsed


def read_manifest(path, args, isa, tier):
    data = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_pairs,
                      parse_constant=invalid_constant)
    require(data["channel"] == args.channel, "manifest channel mismatch")
    version = data["version"]
    require(re.fullmatch(VERSION, version) is not None, "invalid manifest version")
    require(re.fullmatch(COMMIT, data["commit"]) is not None, "invalid manifest commit")
    require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}", data["tag"]) is not None,
            "invalid manifest tag")
    datetime.datetime.strptime(data["published_utc"], "%Y-%m-%dT%H:%M:%SZ")
    for key in ("sha256sums_url", "installer_url", "release_notes_url"):
        https_url(data[key])
    require(isinstance(data["artifacts"], dict), "invalid artifact index")
    for architecture, tiers in data["artifacts"].items():
        require(architecture in ISAS and isinstance(tiers, dict), "invalid artifact ISA")
        for tier_name, artifact in tiers.items():
            require(tier_name in TIERS, "invalid artifact tier")
            target = "{}-{}".format(architecture, tier_name)
            tar_name = "picoscreen-{}-{}.tar.gz".format(version, target)
            zip_name = "picoscreen-{}.zip".format(target)
            for url, filename, digest, size in (("tar_url", tar_name, "sha256", "size_bytes"),
                                               ("zip_url", zip_name, "zip_sha256", "zip_size_bytes")):
                path = https_url(artifact[url]).path
                require(path.rsplit("/", 1)[-1] == filename, "invalid artifact filename")
                require(re.fullmatch(DIGEST, artifact[digest]) is not None, "invalid artifact digest")
                require(type(artifact[size]) is int and 0 < artifact[size] <= MAX_ARCHIVE,
                        "invalid artifact size")
    artifact = data["artifacts"].get(isa, {}).get(tier)
    require(artifact is not None, "no artifact for {} {}".format(isa, tier))
    return data, artifact


def verify_archive(archive, sums, artifact, name):
    pattern = re.compile(rb"([^ ]+) [ *]" + re.escape(name.encode("ascii")))
    matches = []
    for line in sums.read_bytes().splitlines():
        match = pattern.fullmatch(line)
        if match:
            matches.append(match[1])
    require(len(matches) == 1, "checksum entry missing or duplicated")
    digest_bytes = artifact["sha256"].encode("ascii")
    require(matches[0] == digest_bytes, "manifest and SHA256SUMS digest mismatch")
    require(archive.stat().st_size == artifact["size_bytes"], "archive size mismatch")
    digest = hashlib.sha256()
    with archive.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    require(digest.hexdigest() == artifact["sha256"], "archive digest mismatch")


def unpack(archive, stage, stem):
    seen = {}
    total = 0
    expanded = stage / "release.tar"
    with gzip.open(archive, "rb") as source, expanded.open("xb") as target:
        for chunk in iter(lambda: source.read(65536), b""):
            total += len(chunk)
            require(total <= MAX_TREE, "archive expansion limit exceeded")
            target.write(chunk)
    with tarfile.open(expanded, "r|") as source:
        for member in source:
            parts = member.name.split("/")
            require(len(seen) < 1024 and len(parts) <= 16, "archive entry limit exceeded")
            require(parts[0] == stem and all(re.fullmatch(r"[A-Za-z0-9._-]{1,128}", p)
                    and p not in (".", "..") for p in parts), "unsafe archive path")
            require(member.name not in seen, "duplicate archive entry")
            require(member.type in (tarfile.DIRTYPE, tarfile.REGTYPE, tarfile.AREGTYPE)
                    and not member.issparse(), "archive special member")
            require(member.size >= 0 and (not member.isdir() or member.size == 0),
                    "invalid archive member size")
            require(parts[0] != member.name or member.isdir(), "invalid archive root")
            require(not (member.mode & 0o7000), "invalid archive file mode")
            seen[member.name] = member.isdir()
    require(seen.get(stem + "/install.sh") is False
            and seen.get(stem + "/BUILD-INFO") is False, "bundle files missing")
    for name in seen:
        parts = name.split("/")
        require(all(seen.get("/".join(parts[:i]), True) for i in range(1, len(parts))),
                "archive file used as directory")
    with tarfile.open(expanded, "r|") as source:
        for member in source:
            target = stage / member.name
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                with source.extractfile(member) as content, target.open("xb") as output:
                    shutil.copyfileobj(content, output)
                target.chmod(0o755 if member.mode & 0o111 else 0o644)
    return stage / stem


def identity_bytes(path):
    with path.open("rb") as file:
        data = file.read(4097)
    require(len(data) <= 4096, "BUILD-INFO too large")
    return data


def parse_identity(data):
    return unique_pairs(line.split("=", 1) for line in data.decode("utf-8").splitlines())


def file_sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def version_tuple(text):
    require(re.fullmatch(VERSION, text) is not None, "invalid version")
    return tuple(map(int, text.split(".")))


def check_identities(bundle, prefix, data, isa, tier, allow_unknown, guarded=False):
    expected = {"version": data["version"], "commit": data["commit"], "isa": isa, "tier": tier}
    identity = parse_identity(identity_bytes(bundle / "BUILD-INFO"))
    require(all(identity.get(key) == value for key, value in expected.items()),
            "bundle BUILD-INFO mismatch")
    for key, path in (("binary_sha256", "picoscreen"),
                      ("config_sha256", "config/picoscreen.cfg.example"),
                      ("layout_sha256", "config/layout.toml")):
        require(file_sha256(bundle / path) == identity.get(key), "bundle content digest mismatch")
    installed = prefix / "bin" / "BUILD-INFO"
    binary = prefix / "bin" / "picoscreen"
    require(not installed.is_symlink() and not binary.is_symlink(),
            "installed build paths must not be symbolic links")
    binary_sha = info_sha = "absent"
    current_version = None
    if binary.exists():
        require(binary.is_file(), "installed binary is not a regular file")
        binary_sha = file_sha256(binary)
    if installed.exists():
        require(installed.is_file(), "installed BUILD-INFO is not a regular file")
        raw = identity_bytes(installed)
        info_sha = hashlib.sha256(raw).hexdigest()
        try:
            current = parse_identity(raw)
            if (binary_sha != "absent" and current.get("binary_sha256") == binary_sha
                    and re.fullmatch(COMMIT, current.get("commit", ""))
                    and current.get("isa") in ISAS and current.get("tier") in TIERS):
                current_version = version_tuple(current.get("version", ""))
        except ValueError:
            pass
    if current_version is not None:
        if guarded:
            require(current["isa"] == isa and current["tier"] == tier,
                    "self-update cannot change installed architecture or tier")
        require(current_version <= version_tuple(data["version"]),
                "downgrade refused")
        if guarded and current_version == version_tuple(data["version"]):
            require(current["commit"] != data["commit"], "confirmed release already installed")
    elif binary_sha != "absent" or info_sha != "absent":
        require(allow_unknown, "unknown installed identity; confirm with --allow-unknown-installed")
    return binary_sha, info_sha


def auto_tier():
    with open("/proc/meminfo", encoding="ascii") as info:
        available = next(int(line.split()[1]) for line in info if line.startswith("MemAvailable:"))
    for tier, budget in (("balanced", 10239), ("eco", 5120), ("ultra-eco", 3584)):
        if available >= budget:
            return tier
    raise ValueError("available memory below the ultra-eco budget")


def auto_board():
    for path in ("/proc/device-tree/model", "/sys/firmware/devicetree/base/model"):
        try:
            with open(path, "rb") as device:
                model = device.read(256).lower()
        except OSError:
            continue
        if b"centauri" in model:
            return "centauri-carbon-2"
        if b"k1 max" in model or b"k1-max" in model:
            return "k1-max"
    return "generic"


def run(args, machine):
    require(args.yes or args.verify_confirmed, "--yes is required")
    require(sys.version_info >= (3, 8), "Python 3.8 or later is required")
    if args.with_moonraker_updater:
        require(args.prefix and args.moonraker_config and args.channel == "stable",
                "Moonraker ZIP setup requires --prefix, --moonraker-config and stable channel")
        require(not args.verify_confirmed, "Moonraker ZIP setup is separate from native self-update")
    else:
        require(not args.moonraker_config and args.moonraker_restart == "manual",
                "Moonraker configuration options require --with-moonraker-updater")
    prefix = Path(args.prefix or os.path.join(os.path.expanduser("~"), ".local"))
    require(prefix.is_absolute(), "prefix must be absolute")
    if args.oem_policy:
        require(Path(args.oem_policy).is_file(), "OEM policy file is missing")
    isa = args.isa
    require(sys.byteorder == "little", "unsupported big-endian target")
    if isa is None:
        isa = {"armv7l": "armv7", "armv7": "armv7", "aarch64": "aarch64",
               "arm64": "aarch64", "x86_64": "x86_64", "amd64": "x86_64", "mips": "mipsel", "mipsel": "mipsel"}.get(machine)
    require(isa in ISAS, "unsupported ISA: " + machine)
    tier = args.tier or auto_tier()
    board = args.board or auto_board()
    port = args.moonraker_port
    if port is None:
        port = 80 if board == "centauri-carbon-2" else 7125
    require(1 <= port <= 65535, "invalid Moonraker port")
    confirmed_ms = None
    if args.guard_update:
        require(re.fullmatch(r"[0-9]{1,16}", args.guard_update[2]), "invalid confirmation clock")
        confirmed_ms = int(args.guard_update[2])
    # Printer /tmp can be a nearly full RAM filesystem. Stage guarded
    # updates on the same persistent volume as the installed binary.
    staging_dir = prefix / "bin" if args.guard_update else None
    with tempfile.TemporaryDirectory(prefix="picoscreen-install.", dir=staging_dir) as temporary:
        stage = Path(temporary)
        manifest = stage / "manifest.json"
        sums = stage / "SHA256SUMS"
        archive = stage / "release.tar.gz"
        manifest_url = args.manifest_url or BASE + args.channel + ".json"
        https_url(manifest_url)
        download(manifest_url, manifest, 128 * 1024, confirmed_ms)
        data, artifact = read_manifest(manifest, args, isa, tier)
        if args.verify_confirmed:
            require(tuple(args.verify_confirmed) == (data["version"], data["commit"],
                                                      artifact["sha256"]),
                    "confirmed release changed; check and confirm again")
        stem = "picoscreen-{}-{}-{}".format(data["version"], isa, tier)
        download(data["sha256sums_url"], sums, 128 * 1024, confirmed_ms)
        download(artifact["tar_url"], archive, artifact["size_bytes"], confirmed_ms)
        verify_archive(archive, sums, artifact, stem + ".tar.gz")
        bundle = unpack(archive, stage, stem)
        binary_sha, info_sha = check_identities(bundle, prefix, data, isa, tier,
                                               args.allow_unknown_installed, bool(args.guard_update))
        if args.verify_confirmed and not args.guard_update:
            print("confirmed artifact verified")
            return
        command = ["sh", str(bundle / "install.sh"), "--upgrade", "--yes", "--prefix", str(prefix),
                   "--expect-installed", binary_sha, info_sha]
        if args.guard_update:
            require(binary_sha != "absent", "installed binary missing")
            helper, policy, confirmed = args.guard_update
            command.extend(["--guarded-update", helper, policy, str(port), confirmed, args.channel,
                            isa, tier, *args.verify_confirmed])
        if args.oem_disable_dev:
            command.append("--oem-disable-dev")
        if args.oem_hide_cfg:
            command.append("--oem-hide-cfg")
        if args.oem_policy:
            command.extend(["--oem-policy", args.oem_policy])
        if args.with_moonraker_updater:
            command.extend(["--with-moonraker-updater", "--moonraker-config", args.moonraker_config,
                            "--moonraker-channel", args.channel,
                            "--moonraker-restart", args.moonraker_restart])
        subprocess.run(command, env=dict(os.environ, PICOSCREEN_BOARD_ID=board,
                                         PICOSCREEN_MOONRAKER_PORT=str(port)),
                       stdin=subprocess.DEVNULL, check=True)


parser = argparse.ArgumentParser(prog="get-picoscreen.sh")
parser.add_argument("--channel", choices=("stable", "beta", "nightly"), default="stable")
parser.add_argument("--isa", choices=ISAS)
parser.add_argument("--tier", choices=TIERS)
parser.add_argument("--board", choices=BOARDS)
parser.add_argument("--moonraker-port", type=int)
parser.add_argument("--allow-unknown-installed", action="store_true")
parser.add_argument("--prefix")
parser.add_argument("--yes", "-y", action="store_true")
parser.add_argument("--oem-disable-dev", action="store_true")
parser.add_argument("--oem-hide-cfg", action="store_true")
parser.add_argument("--oem-policy")
parser.add_argument("--with-moonraker-updater", action="store_true")
parser.add_argument("--moonraker-config")
parser.add_argument("--moonraker-restart", choices=("manual", "systemd"), default="manual")
parser.add_argument("--verify-confirmed", nargs=3, metavar=("VERSION", "COMMIT", "SHA256"),
                    help=argparse.SUPPRESS)
parser.add_argument("--manifest-url", help=argparse.SUPPRESS)
parser.add_argument("--guard-update", nargs=3, help=argparse.SUPPRESS)
try:
    arguments = parser.parse_args(sys.argv[2:])
    require(not arguments.manifest_url or arguments.verify_confirmed,
            "manifest URL override requires a confirmed artifact")
    require(not arguments.guard_update or (arguments.verify_confirmed and arguments.yes
            and not arguments.oem_disable_dev and not arguments.oem_hide_cfg
            and not arguments.oem_policy), "invalid guarded update arguments")
    run(arguments, sys.argv[1])
except (OSError, EOFError, ValueError, TypeError, KeyError, AttributeError, RecursionError,
        StopIteration, tarfile.TarError, subprocess.SubprocessError) as error:
    parser.exit(1, "get-picoscreen.sh: {}\n".format(error))
PY
