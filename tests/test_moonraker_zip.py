#!/usr/bin/env python3
"""Offline two-release fixture for Moonraker zip deployment semantics."""
import json
import shutil
import stat
import sys
import tempfile
import zipfile
from pathlib import Path


def make_release(root: Path, version: str, payload: str) -> Path:
    path = root / "picoscreen-armv7-balanced.zip"
    with zipfile.ZipFile(path, "w") as archive:
        info = {
            "project_name": "picoscreen",
            "project_owner": "MrScarl3t",
            "version": version,
            "asset_name": "picoscreen-armv7-balanced.zip",
        }
        archive.writestr("release_info.json", json.dumps(info))
        entry = zipfile.ZipInfo("bin/picoscreen")
        entry.external_attr = 0o100755 << 16
        archive.writestr(entry, payload)
        archive.writestr("bin/BUILD-INFO", f"version={version}\n")
        archive.writestr("etc/default.cfg", f"version={version}\n")
    return path


def extract(install: Path, release: Path) -> None:
    persistent = {}
    for relative in (Path("etc/local.cfg"), Path("var/state")):
        source = install / relative
        if source.exists():
            persistent[relative] = source.read_bytes()
    if install.exists():
        shutil.rmtree(install)
    install.mkdir(parents=True)
    with zipfile.ZipFile(release) as archive:
        for entry in archive.infolist():
            destination = Path(archive.extract(entry, install))
            destination.chmod((entry.external_attr >> 16) & 0o777 or 0o644)
    for relative, content in persistent.items():
        destination = install / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(content)


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="picoscreen-moonraker-") as temporary:
        root = Path(temporary)
        install = root / "install"
        (install / "etc").mkdir(parents=True)
        (install / "var").mkdir()
        (install / "etc/local.cfg").write_text("local=yes\n")
        (install / "var/state").write_text("state=old\n")
        first = make_release(root, "v0.0.1", "one\n")
        extract(install, first)
        second = make_release(root, "v0.0.2", "two\n")
        extract(install, second)
        assert (install / "bin/picoscreen").read_text() == "two\n"
        assert stat.S_IMODE((install / "bin/picoscreen").stat().st_mode) & 0o111
        assert (install / "etc/local.cfg").read_text() == "local=yes\n"
        assert (install / "var/state").read_text() == "state=old\n"
        info = json.loads((install / "release_info.json").read_text())
        assert info["version"] == "v0.0.2"
        assert info["asset_name"] == "picoscreen-armv7-balanced.zip"
    print("ok - Moonraker two-version ZIP fixture")
    return 0


if __name__ == "__main__":
    sys.exit(main())
