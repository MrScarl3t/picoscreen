#!/usr/bin/env python3
"""Stage a channel update while retaining previously published channels."""
import argparse
import json
import shutil
from pathlib import Path
from urllib.parse import urlparse

CHANNELS = ("stable", "beta", "nightly")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--channel", choices=CHANNELS, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--sha256sums", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists() and any(args.output.iterdir()):
        parser.error("output must be an empty directory")
    doc = json.loads(args.manifest.read_text(encoding="utf-8"))
    if doc.get("channel") != args.channel:
        parser.error("manifest channel mismatch")
    expected = f"{args.channel}-SHA256SUMS"
    checksum_url = urlparse(doc.get("sha256sums_url", ""))
    if checksum_url.scheme != "https" or not checksum_url.hostname or Path(checksum_url.path).name not in (expected, "SHA256SUMS"):
        parser.error("invalid manifest checksum URL")
    channels = args.output / "channels"
    channels.mkdir(parents=True, exist_ok=True)
    if args.previous:
        for channel in CHANNELS:
            if channel == args.channel:
                continue
            manifest = args.previous / "channels" / f"{channel}.json"
            checksums = args.previous / "channels" / f"{channel}-SHA256SUMS"
            if manifest.exists() != checksums.exists():
                parser.error(f"incomplete previous channel: {channel}")
            if manifest.exists():
                previous_doc = json.loads(manifest.read_text(encoding="utf-8"))
                if previous_doc.get("channel") != channel:
                    parser.error(f"invalid previous channel: {channel}")
                shutil.copyfile(manifest, channels / manifest.name)
                shutil.copyfile(checksums, channels / checksums.name)
    shutil.copyfile(args.manifest, channels / f"{args.channel}.json")
    shutil.copyfile(args.sha256sums, channels / expected)
    shutil.copyfile(Path(__file__).resolve().parent.parent / "packaging/get-picoscreen.sh",
                    args.output / "get-picoscreen.sh")
    (args.output / "index.html").write_text(
        '<!doctype html><html lang="en"><meta charset="utf-8">'
        '<title>PicoScreen releases</title><h1>PicoScreen releases</h1>'
        '<p><a href="https://github.com/MrScarl3t/picoscreen/releases">Releases</a></p>'
        '</html>\n', encoding="utf-8")


if __name__ == "__main__":
    main()
