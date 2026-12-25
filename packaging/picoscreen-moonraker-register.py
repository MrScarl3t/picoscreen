#!/usr/bin/env python3
"""Prepare or install a PicoScreen-managed section in an explicit Moonraker config."""

import argparse
import configparser
import errno
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
import time


START = b"# BEGIN PICOSCREEN MANAGED UPDATE"
END = b"# END PICOSCREEN MANAGED UPDATE"
MAX_CONFIG = 1024 * 1024
SECTION = re.compile(rb"^\s*\[([^]]+)\]\s*(?:[#;].*)?$")
MANAGED = b"update_manager picoscreen"
EXPOSED_CFG = "picoscreen.cfg"
LOCK_OWNER = "owner"
LOCK_REAP_PREFIX = "recover."
LOCK_STALE_SECONDS = 900
INSTALL_LOCK_SNAPSHOT = re.compile(
    r"(?:BUILD-INFO(?:\.bak)?|picoscreen(?:\.bak(?:\.sha256)?)?|policy\.cfg|"
    r"picoscreen-launch|get-picoscreen\.sh|picoscreen-self-update\.sh)"
    r"\.previous(?:\.pending)?")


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


def config_tree(root):
    """Validate the include graph and capture files used to check registration."""
    files = {}
    manager_enabled = False

    def visit(path, depth):
        nonlocal manager_enabled
        require(depth < 32 and len(files) < 128, "Moonraker config includes too many files")
        require(path == path.resolve(strict=True), "Moonraker config path contains a symbolic link")
        raw, metadata = read_config(path)
        key = (metadata.st_dev, metadata.st_ino)
        require(key not in files, "repeated or recursive Moonraker config include")
        files[key] = (path, raw, snapshot(metadata))
        source_lines = []
        option_indent = -1
        after_include = False
        for line in raw.decode("utf-8").splitlines():
            line = re.split(r" +[#;]", line.expandtabs(4), maxsplit=1)[0].rstrip()
            stripped = line.lstrip()
            if not stripped or stripped.startswith(("#", ";")):
                continue
            indent = len(line) - len(stripped)
            if option_indent >= 0 and indent > option_indent:
                source_lines.append(line)
                continue
            header = SECTION.fullmatch(line.encode())
            if header is None:
                require(not after_include and not stripped.startswith("["),
                        "malformed Moonraker config section")
                option_indent = indent
                source_lines.append(line)
                continue
            option_indent = -1
            section = header[1].decode()
            after_include = section.startswith("include ")
            if after_include:
                pattern = section[8:].strip()
                require(pattern, "empty Moonraker config include")
                include = Path(pattern)
                matches = (include.parent.glob(include.name) if include.is_absolute()
                           else path.parent.glob(pattern))
                children = sorted(matches)
                require(children, "Moonraker config include matches no files")
                for child in children:
                    normalized = Path(os.path.abspath(child))
                    require(child.resolve(strict=True) == normalized,
                            "Moonraker config path contains a symbolic link")
                    visit(normalized, depth + 1)
            else:
                require(depth == 0 or " ".join(section.lower().split()).encode() != MANAGED,
                        "unmanaged [update_manager picoscreen] exists in included Moonraker config")
                source_lines.append(line)
        parser = configparser.ConfigParser(interpolation=None)
        try:
            parser.read_string("\n".join(source_lines))
            manager_enabled |= parser.has_section("update_manager")
        except configparser.Error:
            raise ValueError("malformed Moonraker configuration") from None

    visit(root, 0)
    return files, manager_enabled


def registered_text(raw, prefix, channel, restart, has_manager=False):
    lines = raw.splitlines(keepends=True)
    begins = [i for i, line in enumerate(lines) if line.strip() == START]
    ends = [i for i, line in enumerate(lines) if line.strip() == END]
    require(len(begins) == len(ends) <= 1 and (not begins or begins[0] < ends[0]),
            "malformed PicoScreen managed config markers")
    own_sections = 0
    sections = []
    for i, line in enumerate(lines):
        match = SECTION.fullmatch(line.rstrip(b"\r\n"))
        if match is None:
            continue
        section = b" ".join(match[1].lower().split())
        sections.append((i, section))
        if section == MANAGED:
            require(begins and begins[0] < i < ends[0],
                    "unmanaged [update_manager picoscreen] already exists")
            own_sections += 1
        elif match[1] == b"update_manager":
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
            re.fullmatch(r"(?:armv7|aarch64|mipsel|x86_64)", fields.get("isa", "")) and
            re.fullmatch(r"(?:ultra-eco|eco|balanced|pro|full|full-custom)", fields.get("tier", "")),
            "invalid build identity for Moonraker ZIP updates")
    expected = {"project_owner": "MrScarl3t", "project_name": "picoscreen",
                "version": "v" + fields["version"],
                "asset_name": "picoscreen-{}-{}.zip".format(fields["isa"], fields["tier"])}
    require(isinstance(release, dict) and all(release.get(k) == v for k, v in expected.items()),
            "release_info.json does not identify a fixed GitHub ZIP asset for this build")


def verify_managed_tree(prefix, bundle, install_lock_fd):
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
                if entry.name == ".picoscreen-install.lock" and install_lock_fd is not None:
                    lock = entry.lstat()
                    held = os.fstat(install_lock_fd)
                    require(stat.S_ISDIR(lock.st_mode) and
                            (lock.st_dev, lock.st_ino) == (held.st_dev, held.st_ino) and
                            all(not item.is_symlink() and item.is_file() and
                                INSTALL_LOCK_SNAPSHOT.fullmatch(item.name)
                                for item in entry.iterdir()),
                            "unexpected installer lock")
                    continue
                approved = ("picoscreen", "BUILD-INFO", "get-picoscreen.sh",
                            "picoscreen-self-update.sh", "picoscreen-launch",
                            "picoscreen-switch.sh", "picoscreen.log",
                            "picoscreen-self-update.log", "picoscreen-self-update.failed.log",
                            "picoscreen.bak", "picoscreen.bak.sha256",
                            "BUILD-INFO.bak")
                generated = re.fullmatch(r"picoscreen\.log\.[0-9]+", entry.name)
                require((entry.name in approved or generated) and
                        not entry.is_symlink() and entry.is_file(),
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


def expose_active_config(config, prefix, hide, check):
    """Keep the editor's file in Moonraker's root and link PicoScreen to it."""
    require(config.is_absolute() and config == config.resolve(strict=True),
            "Moonraker config path must be absolute and contain no symlinks")
    require(re.fullmatch(r"moonraker(?:[-_][A-Za-z0-9._-]+)?[.]conf", config.name),
            "--moonraker-config must identify Moonraker's config file")
    _, moonraker_meta = read_config(config)
    require(prefix.is_absolute() and prefix == prefix.resolve() and prefix != Path("/"),
            "PicoScreen prefix must be absolute and contain no symlinks")

    active = prefix / "etc/picoscreen/picoscreen.cfg"
    public = config.with_name(EXPOSED_CFG)
    hidden = prefix / "var/.picoscreen.cfg"
    require(active.parent == active.parent.resolve() and
            prefix not in public.parents and config.parent not in active.parents,
            "PicoScreen settings directory must be outside the Moonraker root and contain no symlinks")
    owned_link = active.is_symlink() and os.readlink(active) == str(public)
    require(not active.is_symlink() or owned_link,
            "PicoScreen user config points to a different location")

    if hide or hidden.exists() or hidden.is_symlink():
        if owned_link and not check:
            private_data, _ = read_config(hidden)
            public_meta = None
            if public.exists() or public.is_symlink():
                public_data, public_meta = read_config(public)
                require(public_data == private_data, "File Manager config changed during OEM migration; retry")
            active.unlink()
            try:
                if public_meta is not None:
                    require(snapshot(public.lstat()) == snapshot(public_meta),
                            "File Manager config changed during OEM migration; retry")
                    public.unlink()
            except (OSError, ValueError):
                active.symlink_to(public)
                raise
        return

    if owned_link:
        read_config(public)
        return
    require(not public.exists() and not public.is_symlink(),
            "Moonraker config root already contains picoscreen.cfg")
    if check:
        return

    data, original = read_config(active)
    staged = save_staged(config.parent, data, moonraker_meta,
                         (stat.S_IMODE(original.st_mode) & 0o666) | 0o600)
    published = False
    try:
        # link() atomically claims the filename and fails if a file appeared.
        os.link(staged, public, follow_symlinks=False)
        published = True
        with tempfile.TemporaryDirectory(prefix=".picoscreen-link-", dir=active.parent) as temp:
            alias = Path(temp) / EXPOSED_CFG
            alias.symlink_to(public)
            require(snapshot(active.lstat()) == snapshot(original),
                    "PicoScreen user config changed during exposure; retry")
            os.replace(alias, active)
            published = False
    finally:
        if published:
            try:
                current = public.lstat()
                saved = staged.lstat()
                if (current.st_dev, current.st_ino) == (saved.st_dev, saved.st_ino):
                    public.unlink()
            except FileNotFoundError:
                pass
        staged.unlink(missing_ok=True)


def lock_owner_stale(raw):
    try:
        fields = raw.decode("ascii").split()
        require(len(fields) == 2, "invalid Moonraker lock owner")
        pid, started = int(fields[0]), int(fields[1])
    except (UnicodeDecodeError, ValueError):
        return True
    if not (1 < pid <= 4194304) or started < 0:
        return True
    if time.time() - started > LOCK_STALE_SECONDS:
        return True
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return True
    except PermissionError:
        return False
    except OSError:
        return False
    try:
        fields = Path("/proc", str(pid), "stat").read_bytes().rsplit(b")", 1)[-1].split()
        if not fields or fields[0] in (b"Z", b"X"):
            return True
    except FileNotFoundError:
        return True
    except OSError:
        pass
    return False


def try_create_lock(lock):
    directory = Path(tempfile.mkdtemp(prefix=lock.name + ".", dir=lock.parent))
    try:
        owner = directory / LOCK_OWNER
        fd = os.open(owner, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
        with os.fdopen(fd, "wb") as output:
            output.write(f"{os.getpid()} {int(time.time())}\n".encode("ascii"))
            output.flush()
            os.fsync(output.fileno())
        try:
            os.rename(directory, lock)
            return True
        except OSError as exc:
            if exc.errno in (errno.EEXIST, errno.ENOTEMPTY):
                return False
            raise
    finally:
        if directory.exists():
            try:
                (directory / LOCK_OWNER).unlink(missing_ok=True)
                directory.rmdir()
            except OSError:
                pass


def recover_stale_lock(lock):
    try:
        fd = os.open(lock, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    except FileNotFoundError:
        return True
    try:
        try:
            owner_fd = os.open(LOCK_OWNER, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK,
                               dir_fd=fd)
        except FileNotFoundError:
            owner_raw = None
        else:
            with os.fdopen(owner_fd, "rb") as source:
                info = os.fstat(source.fileno())
                require(stat.S_ISREG(info.st_mode), "invalid Moonraker lock owner")
                owner_raw = source.read(129)
            require(len(owner_raw) <= 128 and b"\0" not in owner_raw,
                    "invalid Moonraker lock owner")
        if owner_raw is not None:
            if not lock_owner_stale(owner_raw):
                return False
            claim = f"{LOCK_REAP_PREFIX}{os.getpid()}.{time.time_ns()}"
            try:
                os.rename(LOCK_OWNER, claim, src_dir_fd=fd, dst_dir_fd=fd)
            except FileNotFoundError:
                return True
            try:
                os.unlink(claim, dir_fd=fd)
            except FileNotFoundError:
                pass
            try:
                os.rmdir(lock)
            except FileNotFoundError:
                pass
            except OSError as exc:
                if exc.errno in (errno.ENOTEMPTY, errno.EEXIST):
                    return False
                raise
            return True
        entries = os.listdir(fd)
        if not all(name.startswith(LOCK_REAP_PREFIX) for name in entries):
            return False
        for name in entries:
            try:
                os.unlink(name, dir_fd=fd)
            except FileNotFoundError:
                pass
        try:
            os.rmdir(lock)
        except FileNotFoundError:
            pass
        except OSError as exc:
            if exc.errno in (errno.ENOTEMPTY, errno.EEXIST):
                return False
            raise
        return True
    finally:
        os.close(fd)


def acquire_lock(lock):
    for _ in range(3):
        if try_create_lock(lock):
            return
        if not recover_stale_lock(lock):
            raise ValueError("Moonraker config lock is held by another registration")
    raise ValueError("could not acquire Moonraker config lock")


def register(config, prefix, channel, restart, check, bundle, install_lock_fd):
    require(channel == "stable", "Moonraker ZIP registration supports only the stable channel")
    require(config.is_absolute() and re.fullmatch(r"moonraker(?:[-_][A-Za-z0-9._-]+)?\.conf",
                                                 config.name),
            "--moonraker-config must be an absolute path to the Moonraker configuration")
    require(not config.is_symlink(), "Moonraker config is a symbolic link")
    require(not prefix.is_symlink(), "Moonraker ZIP prefix is a symbolic link")
    config = config.resolve()
    prefix = prefix.resolve()
    require(re.fullmatch(r"/[A-Za-z0-9._/-]+", str(prefix))
            and prefix.name.lower() == "picoscreen"
            and prefix not in config.parents and config.parent not in (prefix, *prefix.parents),
            "Moonraker ZIP updates require a dedicated picoscreen prefix outside the config directory")
    for ancestor in (prefix, *prefix.parents):
        require(not (ancestor / ".git").exists(), "Moonraker ZIP prefix is inside a Git checkout")
    verify_managed_tree(prefix, bundle, install_lock_fd)
    tree, has_manager = config_tree(config)
    _, raw, original = next(iter(tree.values()))
    replacement = registered_text(raw, prefix, channel, restart, has_manager)
    if check or raw == replacement:
        return
    # Serialize writers for the same config directory without creating an
    # entry for Moonraker's file manager to discover inside that directory.
    lock = config.parent.with_name(config.parent.name + ".picoscreen-moonraker.lock")
    acquire_lock(lock)
    staged = backup = None
    committed = False
    try:
        current, current_stat = read_config(config)
        require(current == raw and snapshot(current_stat) == original,
                "Moonraker config changed during registration; retry")
        staged = save_staged(config.parent, replacement, current_stat, stat.S_IMODE(current_stat.st_mode))
        backup = save_staged(config.parent, raw, current_stat, 0o600)
        os.replace(backup, config.with_name(config.name + ".picoscreen.bak"))
        backup = None
        require(config_tree(config) == (tree, has_manager),
                "Moonraker config or includes changed during registration; retry")
        os.replace(staged, config)
        committed = True
        staged = None
    finally:
        try:
            if staged is not None:
                staged.unlink(missing_ok=True)
            if backup is not None:
                backup.unlink(missing_ok=True)
        finally:
            try:
                (lock / LOCK_OWNER).unlink(missing_ok=True)
                lock.rmdir()
            except OSError:
                if not committed:
                    raise
                print("Moonraker registration succeeded; could not remove config lock",
                      file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--expose-config", action="store_true")
    parser.add_argument("--oem-hide-cfg", action="store_true")
    parser.add_argument("--install-lock-fd", type=int, help=argparse.SUPPRESS)
    parser.add_argument("--release-info", type=Path)
    parser.add_argument("--build-info", type=Path)
    parser.add_argument("config", type=Path)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("channel", choices=("stable", "beta"))
    parser.add_argument("restart", choices=("manual", "systemd"))
    args = parser.parse_args()
    try:
        require(args.channel == "stable", "Moonraker ZIP registration supports only the stable channel")
        if args.expose_config:
            expose_active_config(args.config, args.prefix, args.oem_hide_cfg, args.check)
        else:
            require(args.release_info and args.build_info and not args.oem_hide_cfg,
                    "registration requires --release-info and --build-info")
            validate_release(args.release_info, args.build_info)
            register(args.config, args.prefix, args.channel, args.restart, args.check,
                     args.build_info.parent, args.install_lock_fd)
    except (OSError, ValueError) as error:
        parser.exit(1, "Moonraker updater registration: {}\n".format(error))
