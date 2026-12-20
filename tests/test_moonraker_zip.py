#!/usr/bin/env python3
"""Exercise the Moonraker ZIP layout and top-level persistence offline."""
import configparser
import json
from pathlib import Path
import runpy
import shutil
import stat
import sys
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]


def make_release(path: Path, version: str) -> None:
    with zipfile.ZipFile(path, "w") as archive:
        info = {
            "project_name": "picoscreen",
            "project_owner": "MrScarl3t",
            "version": version,
            "asset_name": path.name,
        }
        archive.writestr("release_info.json", json.dumps(info))
        for name in ("picoscreen", "picoscreen-launch", "picoscreen-switch.sh",
                     "picoscreen-self-update.sh", "get-picoscreen.sh"):
            entry = zipfile.ZipInfo("bin/" + name)
            entry.external_attr = 0o100755 << 16
            archive.writestr(entry, version)
        archive.writestr("bin/BUILD-INFO", f"version={version[1:]}\nisa=armv7\ntier=balanced\n")


def extract(install: Path, release: Path, persistent: list) -> None:
    # Moonraker moves the configured top-level paths out of the installation,
    # replaces the tree, restores archive modes, then moves those paths back.
    with tempfile.TemporaryDirectory(dir=install.parent) as temporary:
        storage = Path(temporary)
        for relative in persistent:
            source = install / relative
            if source.exists():
                shutil.move(source, storage / relative)
        shutil.rmtree(install)
        install.mkdir()
        with zipfile.ZipFile(release) as archive:
            for entry in archive.infolist():
                destination = Path(archive.extract(entry, install))
                destination.chmod((entry.external_attr >> 16) & 0o777)
        for source in storage.iterdir():
            destination = install / source.name
            assert not destination.exists(), f"ZIP contains persistent path {source.name}"
            shutil.move(source, destination)


def verify_install(install: Path, release: Path, version: str) -> None:
    contents = {
        "etc/picoscreen/picoscreen.cfg": "[connection]\nlocal=yes\n",
        "etc/picoscreen/policy.cfg": "[policy]\nallow_dev_mode = false\n",
        "var/.picoscreen.cfg": "private config\n",
        "var/state": "state=old\n",
    }
    for relative, value in contents.items():
        path = install / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(value)
    hidden = install / "var/.picoscreen.cfg"
    hidden.chmod(0o600)
    registrar = runpy.run_path(str(ROOT / "packaging/picoscreen-moonraker-register.py"))
    managed = registrar["registered_text"](b"[update_manager]\n", install, "stable", "manual")
    config = configparser.ConfigParser()
    config.read_string(managed.decode())
    section = config["update_manager picoscreen"]
    assert section["type"] == "zip" and section["channel"] == "stable"
    persistent = section["persistent_files"].split()
    assert persistent == ["etc", "var"]

    extract(install, release, persistent)
    for name in ("picoscreen", "picoscreen-launch", "picoscreen-switch.sh",
                 "picoscreen-self-update.sh", "get-picoscreen.sh"):
        assert stat.S_IMODE((install / "bin" / name).stat().st_mode) & 0o111, name
    for relative, value in contents.items():
        assert (install / relative).read_text() == value, relative
    assert stat.S_IMODE(hidden.stat().st_mode) == 0o600
    info = json.loads((install / "release_info.json").read_text())
    assert info["version"] == version
    assert info["asset_name"] == release.name
    assert f"version={version[1:]}" in (install / "bin/BUILD-INFO").read_text().splitlines()
    registrar["validate_release"](install / "release_info.json", install / "bin/BUILD-INFO")


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="picoscreen-moonraker-") as temporary:
        root = Path(temporary)
        install = root / "install"
        if len(sys.argv) == 3:
            verify_install(install, Path(sys.argv[1]), sys.argv[2])
        else:
            release = root / "picoscreen-armv7-balanced.zip"
            for version in ("v0.0.1", "v0.0.2", "v0.0.1"):
                make_release(release, version)
                verify_install(install, release, version)
                assert (install / "bin/picoscreen").read_text() == version
    print("ok - Moonraker ZIP deployment preserves configuration and policy")
    return 0


if __name__ == "__main__":
    sys.exit(main())
