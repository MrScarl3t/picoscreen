#!/usr/bin/env python3
"""Generate a channel manifest from a complete local release directory."""
import argparse, hashlib, json, re, sys, tarfile, zipfile
from datetime import datetime
from urllib.parse import urlparse
from pathlib import Path

ISAS = ("armv7", "aarch64", "mipsel", "x86_64")
TIERS = ("ultra-eco", "eco", "balanced", "pro", "full", "full-custom")
CHANNELS = {"stable", "beta", "nightly"}

def fail(message):
    raise SystemExit(f"generate-release-manifest: {message}")

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()

def parse_info(text):
    values = {}
    for line in text.splitlines()[:128]:
        if "=" in line:
            key, value = line.split("=", 1)
            if key in values: fail("duplicate BUILD-INFO key")
            values[key] = value
    return values

def zip_text(archive, name):
    info = archive.getinfo(name)
    if info.file_size > 65536:
        fail(f"archive metadata too large: {name}")
    return archive.read(info).decode("utf-8")

def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result: fail("duplicate JSON key")
        result[key] = value
    return result

def safe_name(name):
    parts = name.rstrip('/').split('/')
    return bool(name) and not name.startswith('/') and all(p not in ('', '.', '..') for p in parts) and '\\' not in name and not name.endswith('//')

def validate_zip_members(archive):
    destinations = {}
    total = 0
    for member in archive.infolist():
        name = member.filename
        mode = (member.external_attr >> 16) & 0o170000
        if not safe_name(name) or mode not in (0, 0o100000, 0o040000): fail("unsafe zip member")
        if (member.is_dir() and mode == 0o100000) or (not member.is_dir() and mode == 0o040000): fail("inconsistent zip member type")
        dest = name.rstrip('/')
        if dest in destinations: fail("duplicate zip destination")
        destinations[dest] = member.is_dir()
        total += member.file_size
        if total > 256 * 1024 * 1024: fail("zip contents exceed 256 MiB")
    for dest in destinations:
        parts = dest.split('/')
        for i in range(1, len(parts)):
            parent = '/'.join(parts[:i])
            if parent in destinations and not destinations[parent]: fail("zip file is an ancestor")
    if archive.testzip() is not None: fail("corrupt zip member")

def validate_tar_members(members):
    destinations = {}
    for member in members:
        if not safe_name(member.name) or not (member.isfile() or member.isdir()): fail("unsafe tar member")
        dest = member.name.rstrip('/')
        if dest in destinations: fail("duplicate tar destination")
        destinations[dest] = member.isdir()
    for dest in destinations:
        parts = dest.split('/')
        for i in range(1, len(parts)):
            parent = '/'.join(parts[:i])
            if parent in destinations and not destinations[parent]: fail("tar file is an ancestor")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--release-root", type=Path, required=True)
    parser.add_argument("--channel", choices=sorted(CHANNELS), required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--published-utc", required=True)
    parser.add_argument("--release-notes-url", required=True)
    parser.add_argument("--installer-url", required=True)
    parser.add_argument("--asset-base-url", required=True)
    parser.add_argument("--sha256sums-url", required=True)
    args = parser.parse_args()
    try: datetime.strptime(args.published_utc, "%Y-%m-%dT%H:%M:%SZ")
    except ValueError: fail("published UTC must be a valid ISO-8601 Z timestamp")
    for url in (args.release_notes_url, args.installer_url, args.asset_base_url, args.sha256sums_url):
        parsed = urlparse(url)
        try: parsed.port
        except ValueError: fail("invalid URL port")
        if parsed.scheme != "https" or not parsed.hostname or parsed.username or parsed.password or parsed.query or parsed.fragment:
            fail("URLs must use HTTPS with a host and no credentials/query/fragment")
    root = args.release_root
    sums = root / "SHA256SUMS"
    if not sums.is_file(): fail("missing SHA256SUMS")
    entries = {}
    for line in sums.read_text().splitlines():
        fields = line.split()
        if len(fields) != 2 or not re.fullmatch(r"[0-9a-f]{64}", fields[0]):
            fail("malformed SHA256SUMS entry")
        if fields[1] in entries: fail(f"duplicate checksum entry: {fields[1]}")
        entries[fields[1]] = fields[0]
    version = commit = tag = None
    artifacts = {}
    for isa in ISAS:
        artifacts[isa] = {}
        for tier in TIERS:
            candidates = sorted(root.glob(f"picoscreen-*-{isa}-{tier}.tar.gz"))
            if len(candidates) != 1: fail(f"expected one versioned tar for {isa}/{tier}")
            tar = candidates[0]
            stem = tar.name[:-7]
            tar_name, zip_name = tar.name, f"picoscreen-{isa}-{tier}.zip"
            zipp = root / zip_name
            if not tar.is_file() or not zipp.is_file(): fail(f"missing archive pair for {isa}/{tier}")
            if tar.stat().st_size > 64 * 1024 * 1024 or zipp.stat().st_size > 64 * 1024 * 1024: fail("archive exceeds 64 MiB")
            for name, path in ((tar_name, tar), (zip_name, zipp)):
                if name not in entries: fail(f"missing checksum for {name}")
                actual = digest(path)
                if actual != entries[name]: fail(f"checksum mismatch for {name}")
            try:
                with tarfile.open(tar) as archive:
                    members = archive.getmembers()
                    validate_tar_members(members)
                    member = archive.getmember(f"{stem}/BUILD-INFO")
                    if not member.isfile() or member.size > 65536: fail("invalid tar BUILD-INFO")
                    tar_values = parse_info(archive.extractfile(member).read().decode("utf-8"))
                    binary = archive.getmember(f"{stem}/picoscreen")
                    if not binary.isfile() or not binary.mode & 0o111 or binary.size > 64 * 1024 * 1024: fail("invalid tar executable")
                    tar_hash = hashlib.sha256(archive.extractfile(binary).read()).hexdigest()
                with zipfile.ZipFile(zipp) as archive:
                    validate_zip_members(archive)
                    zip_values = parse_info(zip_text(archive, "bin/BUILD-INFO"))
                    release_info = json.loads(zip_text(archive, "release_info.json"), object_pairs_hook=unique_object)
                    binary = archive.getinfo("bin/picoscreen")
                    if binary.is_dir() or not (binary.external_attr >> 16) & 0o111 or binary.file_size > 64 * 1024 * 1024: fail("invalid zip executable")
                    zip_hash = hashlib.sha256(archive.read(binary)).hexdigest()
            except Exception as exc: fail(f"invalid archive metadata for {stem}: {exc}")
            values = tar_values
            if tar_hash != zip_hash or values.get("binary_sha256") != tar_hash or zip_values.get("binary_sha256") != tar_hash: fail("executable digest mismatch")
            for key in ("version", "commit", "isa", "tier"):
                if not values.get(key): fail(f"BUILD-INFO missing {key} for {stem}")
            if version is None: version, commit = values["version"], values["commit"]
            if not re.fullmatch(r"(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)", version): fail("invalid semantic version")
            if any(int(part) > 999999 for part in version.split(".")): fail("version component exceeds 999999")
            if tar.name != f"picoscreen-{version}-{isa}-{tier}.tar.gz": fail("tar filename does not match BUILD-INFO identity")
            if (values["version"], values["commit"]) != (version, commit): fail("inconsistent BUILD-INFO metadata")
            if values.get("isa") != isa or values.get("tier") != tier: fail(f"BUILD-INFO identity mismatch for {stem}")
            if any(v.get(k) != values.get(k) for v in (tar_values, zip_values) for k in ("version", "commit", "isa", "tier")): fail(f"archive BUILD-INFO mismatch for {stem}")
            if not isinstance(release_info, dict): fail(f"invalid release_info for {stem}")
            if release_info.get("project_name") != "picoscreen" or release_info.get("project_owner") != "MrScarl3t" or release_info.get("asset_name") != zip_name or release_info.get("version") != f"v{version}": fail(f"release_info mismatch for {stem}")
            if tag is None: tag = f"v{version}"
            base = args.asset_base_url.rstrip("/")
            artifacts[isa][tier] = {"tar_url": f"{base}/{tar_name}", "sha256": entries[tar_name], "size_bytes": tar.stat().st_size,
                                    "zip_url": f"{base}/{zip_name}", "zip_sha256": entries[zip_name], "zip_size_bytes": zipp.stat().st_size}
    if len(commit) != 40 or not re.fullmatch(r"[0-9a-f]{40}", commit): fail("BUILD-INFO commit must be 40 lowercase hex")
    manifest = {"channel": args.channel, "version": version, "tag": tag, "commit": commit,
                "published_utc": args.published_utc, "release_notes_url": args.release_notes_url, "installer_url": args.installer_url,
                "sha256sums_url": args.sha256sums_url, "artifacts": artifacts}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")

if __name__ == "__main__": main()
