#!/bin/sh
# Disposable Moonraker registration and installer integration.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
exec python3 -I - "$root" <<'PY'
import hashlib
import json
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import shutil


root = Path(sys.argv[1])
with tempfile.TemporaryDirectory() as work:
    tree = Path(work)
    for channel in ("beta", "nightly"):
        result = subprocess.run(["sh", str(root / "packaging/get-picoscreen.sh"), "--yes",
                                 "--channel", channel, "--with-moonraker-updater",
                                 "--prefix", str(tree / "picoscreen"), "--moonraker-config",
                                 str(tree / "moonraker.conf")], capture_output=True, text=True)
        assert result.returncode != 0 and "stable channel" in result.stderr, result
        assert not (tree / "picoscreen").exists()
    prefix = tree / "managed/picoscreen"
    config = tree / "moonraker/moonraker.conf"
    config.parent.mkdir()
    initial = b"[server]\r\nport: 7125\r\n\r\n[update_manager]\r\n"
    config.write_bytes(initial)
    config.chmod(0o640)
    bundle = tree / "bundle"
    (bundle / "config").mkdir(parents=True)
    files = {"picoscreen": b"installed binary",
             "config/picoscreen.cfg.example": b"[connection]\nmoonraker_url: http://127.0.0.1:7125\n",
             "config/layout.toml": b"layout"}
    for path, data in files.items():
        (bundle / path).write_bytes(data)
    identity = ["version=0.0.2", "isa=armv7", "tier=balanced"]
    for key, path in (("binary_sha256", "picoscreen"),
                      ("config_sha256", "config/picoscreen.cfg.example"),
                      ("layout_sha256", "config/layout.toml")):
        identity.append(key + "=" + hashlib.sha256(files[path]).hexdigest())
    (bundle / "BUILD-INFO").write_text("\n".join(identity) + "\n")
    release = {"project_owner": "MrScarl3t", "project_name": "picoscreen",
               "version": "v0.0.2", "asset_name": "picoscreen-armv7-balanced.zip"}
    release_path = bundle / "release_info.json"
    release_path.write_text(json.dumps(release))
    for name in ("install.sh", "picoscreen-moonraker-register.py"):
        (bundle / name).write_bytes((root / "packaging" / name).read_bytes())
    registrar = bundle / "picoscreen-moonraker-register.py"

    def install(*extra, registered=True):
        args = ["sh", str(bundle / "install.sh"), "--prefix", str(prefix), "--upgrade", "--yes"]
        if registered:
            args += ["--with-moonraker-updater", "--moonraker-config", str(config)]
        return subprocess.run(args + list(extra), text=True, capture_output=True, timeout=15)

    old_unmanaged = initial + b"[update_manager picoscreen]\r\nrepo: other/repo\r\n"
    config.write_bytes(old_unmanaged)
    refused = install()
    assert refused.returncode != 0 and "unmanaged" in refused.stderr, refused
    assert config.read_bytes() == old_unmanaged and not prefix.exists()
    include_root = initial + b"[include components/*.conf]\r\n"
    config.write_bytes(include_root)
    components = config.parent / "components"
    components.mkdir()
    external = components / "external.conf"
    nested = config.parent / "nested.cfg"
    missing = install()
    assert missing.returncode != 0 and "matches no files" in missing.stderr, missing
    external.write_bytes(b"[include ../nested.cfg]\n")
    nested.write_bytes(b"[update_manager picoscreen]\nrepo: unmanaged/repo\n")
    duplicate = install()
    assert duplicate.returncode != 0 and "exists in included" in duplicate.stderr, duplicate
    assert config.read_bytes() == include_root and not prefix.exists()
    nested.write_bytes(b"[broken\n")
    malformed = install()
    assert malformed.returncode != 0 and "malformed Moonraker config" in malformed.stderr, malformed
    nested.unlink()
    nested.symlink_to(config)
    symlinked = install()
    assert symlinked.returncode != 0 and "symbolic link" in symlinked.stderr, symlinked
    nested.unlink()
    nested.write_bytes(b"[include moonraker.conf]\n")
    recursive = install()
    assert recursive.returncode != 0 and "recursive Moonraker config" in recursive.stderr, recursive
    nested.write_bytes(b"[update_manager grumpyscreen]\ntype: zip\n")
    included = install("--moonraker-restart", "systemd")
    assert included.returncode == 0, included
    assert config.read_bytes().startswith(include_root)
    assert b"managed_services: picoscreen\r\n" in config.read_bytes()
    assert external.read_bytes() == b"[include ../nested.cfg]\n"
    assert nested.read_bytes() == b"[update_manager grumpyscreen]\ntype: zip\n"
    config.write_bytes(initial)
    shutil.rmtree(prefix)
    release_path.write_text(json.dumps(dict(release, asset_name="picoscreen-0.0.2-armv7-balanced.zip")))
    refused = install()
    assert refused.returncode != 0 and "fixed GitHub ZIP asset" in refused.stderr, refused
    assert not prefix.exists()
    release_path.write_text(json.dumps(release))

    (prefix / "bin").mkdir(parents=True)
    backup_binary = prefix / "bin/native-backup"
    backup_binary.write_bytes(b"native backup")
    refused = install()
    assert refused.returncode != 0 and "unmanaged bin files" in refused.stderr, refused
    assert backup_binary.read_bytes() == b"native backup" and config.read_bytes() == initial
    backup_binary.unlink()
    (prefix / "bin/picoscreen-switch.sh").write_bytes(b"switch helper")
    (prefix / "bin/picoscreen.log.1").write_bytes(b"runtime log")
    (prefix / "bin/picoscreen-self-update.log").write_bytes(b"update log")
    (prefix / "bin/picoscreen-self-update.failed.log").write_bytes(b"failed update log")
    updater_lock = prefix / "bin/.picoscreen-self-update.lock"
    updater_lock.mkdir()
    refused = install()
    assert refused.returncode != 0 and "unmanaged bin files" in refused.stderr, refused
    assert updater_lock.is_dir() and config.read_bytes() == initial
    updater_lock.rmdir()
    install_lock = prefix / "bin/.picoscreen-install.lock"
    install_lock.mkdir()
    refused = install()
    assert refused.returncode != 0 and "unmanaged bin files" in refused.stderr, refused
    assert install_lock.is_dir() and config.read_bytes() == initial
    install_lock.rmdir()
    (prefix / "bin/picoscreen.bak.sha256").write_bytes(b"checksum")
    symlink_binary = prefix / "bin/picoscreen"
    symlink_binary.symlink_to(bundle / "picoscreen")
    refused = install()
    assert refused.returncode != 0 and "unmanaged bin files" in refused.stderr, refused
    assert symlink_binary.is_symlink() and config.read_bytes() == initial
    symlink_binary.unlink()

    installed = install()
    assert installed.returncode == 0, installed
    registered = config.read_bytes()
    assert registered.startswith(initial)
    assert registered.count(b"[update_manager picoscreen]") == 1
    assert b"type: zip\r\nchannel: stable\r\nrepo: MrScarl3t/picoscreen\r\n" in registered
    assert b"persistent_files:\r\n    etc\r\n    var\r\n" in registered
    assert b"is_system_service: False" in registered
    assert stat.S_IMODE(config.stat().st_mode) == 0o640
    backup = config.with_name("moonraker.conf.picoscreen.bak")
    assert backup.read_bytes() == initial and stat.S_IMODE(backup.stat().st_mode) == 0o600
    assert (prefix / "release_info.json").read_bytes() == release_path.read_bytes()
    installed_config = prefix / "etc/picoscreen/picoscreen.cfg"
    installed_config.write_bytes(b"local preferences\n")
    assert install().returncode == 0
    assert config.read_bytes() == registered and backup.read_bytes() == initial
    assert installed_config.read_bytes() == b"local preferences\n"
    nightly = b"[updates]\n  channel : 2 # Nightly\n[connection]\nport = 7125\n"
    installed_config.write_bytes(nightly)
    installed_config.chmod(0o640)
    result = install()
    assert result.returncode == 0 and "stable (channel = 0)" in result.stderr, result
    assert installed_config.read_bytes() == nightly
    result = install("--switch-moonraker-channel")
    assert result.returncode == 0, result
    assert installed_config.read_bytes() == nightly.replace(b": 2", b": 0")
    assert stat.S_IMODE(installed_config.stat().st_mode) == 0o640
    assert config.read_bytes() == registered
    installed_config.write_bytes(nightly.replace(b": 2", b": +02"))
    result = install("--switch-moonraker-channel")
    assert result.returncode == 0, result
    assert installed_config.read_bytes() == nightly.replace(b": 2", b": 0")
    result = install("--moonraker-channel", "beta", "--moonraker-restart", "systemd")
    assert result.returncode != 0 and "only the stable channel" in result.stderr, result
    assert config.read_bytes() == registered and backup.read_bytes() == initial
    refused = install(registered=False)
    assert refused.returncode != 0 and "Moonraker-managed" in refused.stderr, refused
    assert config.read_bytes() == registered

    failed_prefix = tree / "failed/picoscreen"
    failed_config = tree / "moonraker/moonraker-failed.conf"
    failed_config.write_bytes(initial)
    registrar.write_text(registrar.read_text().replace(
        "        os.replace(staged, config)",
        "        raise OSError('simulated config replace failure')"))
    failed = subprocess.run(["sh", str(bundle / "install.sh"), "--prefix", str(failed_prefix),
                             "--upgrade", "--yes", "--with-moonraker-updater",
                             "--moonraker-config", str(failed_config)],
                            text=True, capture_output=True, timeout=15)
    assert failed.returncode != 0 and "simulated config replace failure" in failed.stderr, failed
    assert (failed_prefix / "bin/picoscreen").read_bytes() == b"installed binary"
    assert not (failed_prefix / "release_info.json").exists()
    assert failed_config.read_bytes() == initial
    manual = subprocess.run(["sh", str(bundle / "install.sh"), "--prefix", str(failed_prefix),
                             "--upgrade", "--yes"], text=True, capture_output=True, timeout=15)
    assert manual.returncode == 0, manual
print("ok - Moonraker config registration, backup, and repeat install")
PY
