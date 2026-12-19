#!/usr/bin/env python3
"""Prepare or install a PicoScreen-managed section in an explicit Moonraker config."""

import argparse
import json
import os
from pathlib import Path
import re
import stat
import tempfile


START = b"# BEGIN PICOSCREEN MANAGED UPDATE"
END = b"# END PICOSCREEN MANAGED UPDATE"
MAX_CONFIG = 1024 * 1024
SECTION = re.compile(rb"^\s*\[([^]]+)\]\s*(?:[#;].*)?$")
MANAGED = b"update_manager picoscreen"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_config(path):
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    with os.fdopen(fd, "rb") as source:
        metadata = os.fstat(source.fileno())
        require(stat.S_ISREG(metadata.st_mode), "Moonraker config must be a regular file")
        raw = source.read(MAX_CONFIG + 1)
    require(len(raw) <= MAX_CONFIG and b"\0" not in raw, "Moonraker config is too large or invalid")
    return raw, metadata


def registered_text(raw, prefix, channel, restart):
    lines = raw.splitlines(keepends=True)
    begins = [i for i, line in enumerate(lines) if line.strip() == START]
    ends = [i for i, line in enumerate(lines) if line.strip() == END]
    require(len(begins) == len(ends) <= 1 and (not begins or begins[0] < ends[0]),
            "malformed PicoScreen managed config markers")
    has_manager = False
    own_sections = 0
    sections = []
    for i, line in enumerate(lines):
        match = SECTION.fullmatch(line.rstrip(b"\r\n"))
        if match is None:
            continue
        section = b" ".join(match[1].lower().split())
        sections.append((i, section))
        require(not section.startswith(b"include "),
                "Moonraker config contains includes; register PicoScreen manually")
        if section == MANAGED:
            require(begins and begins[0] < i < ends[0],
                    "unmanaged [update_manager picoscreen] already exists")
            own_sections += 1
        elif section == b"update_manager":
            has_manager = True
    require(has_manager, "enable [update_manager] before registering PicoScreen")
    if begins:
        require(own_sections == 1 and all(section == MANAGED or not begins[0] < i < ends[0]
                                         for i, section in sections),
                "managed PicoScreen block contains unrelated sections")
        own_section = next(i for i, section in sections if section == MANAGED)
        require(not any(line.strip() and not line.lstrip().startswith((b"#", b";"))
                        for line in lines[begins[0] + 1:own_section]),
                "managed PicoScreen block has unrelated settings")
    newline = b"\r\n" if b"\r\n" in raw else b"\n"
    block = [START, b"[update_manager picoscreen]", b"type: zip",
             ("channel: " + channel).encode(), b"repo: MrScarl3t/picoscreen",
             ("path: " + str(prefix)).encode(), b"persistent_files:", b"    etc", b"    var"]
    block.append(b"managed_services: picoscreen" if restart == "systemd" else
                 b"is_system_service: False")
    block.append(END)
    block = newline.join(block) + newline
    if begins:
        return b"".join(lines[:begins[0]]) + block + b"".join(lines[ends[0]+1:])
    separator = newline if raw.endswith(newline) else newline * 2
    return raw + separator + block


def save_staged(parent, data, metadata, mode):
    with tempfile.NamedTemporaryFile(prefix=".picoscreen-moonraker-", dir=parent,
                                     delete=False) as output:
        target = Path(output.name)
        try:
            if (os.geteuid(), os.getegid()) != (metadata.st_uid, metadata.st_gid):
                os.fchown(output.fileno(), metadata.st_uid, metadata.st_gid)
            os.fchmod(output.fileno(), mode)
            output.write(data)
            output.flush()
            os.fsync(output.fileno())
        except OSError:
            target.unlink()
            raise
    return target


def snapshot(metadata):
    return (metadata.st_dev, metadata.st_ino, metadata.st_size, metadata.st_mtime_ns,
            metadata.st_ctime_ns, metadata.st_mode, metadata.st_uid, metadata.st_gid)


def unique_fields(items):
    result = {}
    for key, value in items:
        require(key not in result, "duplicate release_info.json key")
        result[key] = value
    return result


def validate_release(info, build):
    with info.open("rb") as source:
        raw = source.read(4097)
    with build.open("rb") as source:
        raw_build = source.read(4097)
    require(len(raw) <= 4096 and len(raw_build) <= 4096, "invalid Moonraker release metadata size")
    release = json.loads(raw, object_pairs_hook=unique_fields)
    fields = {}
    for line in raw_build.decode().splitlines():
        key, value = line.split("=", 1)
        require(key not in fields, "duplicate BUILD-INFO key")
        fields[key] = value
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", fields.get("version", "")) and
            re.fullmatch(r"(?:armv7|aarch64|mipsel)", fields.get("isa", "")) and
            re.fullmatch(r"(?:ultra-eco|eco|balanced|pro|full|full-custom)", fields.get("tier", "")),
            "invalid build identity for Moonraker ZIP updates")
    expected = {"project_owner": "MrScarl3t", "project_name": "picoscreen",
                "version": "v" + fields["version"],
                "asset_name": "picoscreen-{}-{}.zip".format(fields["isa"], fields["tier"])}
    require(isinstance(release, dict) and all(release.get(k) == v for k, v in expected.items()),
            "release_info.json does not identify a fixed GitHub ZIP asset for this build")


def verify_managed_tree(prefix, bundle, check):
    if not prefix.exists():
        return
    require(prefix.is_dir(), "Moonraker ZIP prefix is not a directory")
    for path in prefix.iterdir():
        require(not path.is_symlink(), "Moonraker ZIP prefix contains a symbolic link")
        if path.name in ("etc", "var"):
            require(path.is_dir(), "persistent Moonraker path must be a directory")
        elif path.name == "bin":
            require(path.is_dir(), "Moonraker bin path must be a directory")
            for entry in path.iterdir():
                if not check and entry.name == ".picoscreen-install.lock":
                    require(not entry.is_symlink() and entry.is_dir() and not any(entry.iterdir()),
                            "invalid active installer lock")
                    continue
                approved = ("picoscreen", "BUILD-INFO", "get-picoscreen.sh",
                            "picoscreen-self-update.sh", "picoscreen-launch")
                require(entry.name in approved and not entry.is_symlink() and entry.is_file(),
                        "Moonraker would discard unmanaged bin files or native backups")
        elif path.name in ("config", "docs"):
            require(path.is_dir() and (bundle / path.name).is_dir(),
                    "Moonraker ZIP prefix contains an unmanaged directory")
            for child in path.rglob("*"):
                template = bundle / child.relative_to(prefix)
                require(not child.is_symlink() and ((child.is_dir() and template.is_dir())
                        or (child.is_file() and template.is_file())),
                        "Moonraker ZIP prefix contains unmanaged files")
        else:
            require(path.is_file() and (bundle / path.name).is_file(),
                    "Moonraker ZIP prefix contains unmanaged files")


def register(config, prefix, channel, restart, check, bundle):
    require(channel == "stable", "Moonraker ZIP registration supports only the stable channel")
    require(config.is_absolute() and re.fullmatch(r"moonraker(?:[-_][A-Za-z0-9._-]+)?\.conf",
                                                 config.name),
            "--moonraker-config must be an absolute path to the Moonraker configuration")
    require(not config.is_symlink(), "Moonraker config is a symbolic link")
    require(not prefix.is_symlink(), "Moonraker ZIP prefix is a symbolic link")
    config = config.resolve(strict=True)
    prefix = prefix.resolve()
    require(re.fullmatch(r"/[A-Za-z0-9._/-]+", str(prefix))
            and prefix.name.lower() == "picoscreen"
            and prefix not in config.parents and config.parent not in (prefix, *prefix.parents),
            "Moonraker ZIP updates require a dedicated picoscreen prefix outside the config directory")
    for ancestor in (prefix, *prefix.parents):
        require(not (ancestor / ".git").exists(), "Moonraker ZIP prefix is inside a Git checkout")
    verify_managed_tree(prefix, bundle, check)
    raw, metadata = read_config(config)
    replacement = registered_text(raw, prefix, channel, restart)
    if check or raw == replacement:
        return
    lock = config.with_name(config.name + ".picoscreen.lock")
    lock.mkdir(mode=0o700)
    staged = backup = None
    try:
        current, current_stat = read_config(config)
        require(current == raw and snapshot(current_stat) == snapshot(metadata),
                "Moonraker config changed during registration; retry")
        staged = save_staged(config.parent, replacement, metadata, stat.S_IMODE(metadata.st_mode))
        backup = save_staged(config.parent, raw, metadata, 0o600)
        os.replace(backup, config.with_name(config.name + ".picoscreen.bak"))
        backup = None
        current, current_stat = read_config(config)
        require(current == raw and snapshot(current_stat) == snapshot(metadata),
                "Moonraker config changed during registration; retry")
        os.replace(staged, config)
        staged = None
    finally:
        try:
            if staged is not None:
                staged.unlink(missing_ok=True)
            if backup is not None:
                backup.unlink(missing_ok=True)
        finally:
            lock.rmdir()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--release-info", type=Path, required=True)
    parser.add_argument("--build-info", type=Path, required=True)
    parser.add_argument("config", type=Path)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("channel", choices=("stable", "beta"))
    parser.add_argument("restart", choices=("manual", "systemd"))
    args = parser.parse_args()
    try:
        require(args.channel == "stable", "Moonraker ZIP registration supports only the stable channel")
        validate_release(args.release_info, args.build_info)
        register(args.config, args.prefix, args.channel, args.restart, args.check, args.build_info.parent)
    except (OSError, ValueError) as error:
        parser.exit(1, "Moonraker updater registration: {}\n".format(error))
