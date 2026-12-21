#!/usr/bin/env python3
"""Stage a channel update while retaining previously published channels."""
import argparse
import json
import re
import shutil
from pathlib import Path
from urllib.parse import urlparse

CHANNELS = ("stable", "beta", "nightly")
ROOT = Path(__file__).resolve().parents[1]
SITE_ASSETS = ("site.css", "site.js", "benchy.json")
WEB_BUILD = ("picoscreen-web.js", "picoscreen-web.wasm")
WEB_SHELL = ("native.html", "native.js")
WEB_EMBED = ("embed.html",)


def stage_web_demo(output, build, previous):
    if build:
        for filename in WEB_BUILD:
            path = build / filename
            if not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
                raise ValueError(f"missing browser build artifact: {filename}")
            shutil.copyfile(path, output / filename)
        for filename in WEB_SHELL + WEB_EMBED:
            shutil.copyfile(ROOT / "site" / filename, output / filename)
        return True
    if previous and all((previous / filename).is_file() for filename in WEB_BUILD + WEB_SHELL):
        for filename in WEB_BUILD + WEB_SHELL:
            shutil.copyfile(previous / filename, output / filename)
        for filename in WEB_EMBED:
            if (previous / filename).is_file():
                shutil.copyfile(previous / filename, output / filename)
        return True
    return False


def stage_site(output, manifests, has_web_demo):
    versions = []
    for channel, doc in manifests.items():
        version = doc.get("version")
        if isinstance(version, str) and re.fullmatch(r"(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2}", version):
            versions.append((tuple(map(int, version.split("."))), -CHANNELS.index(channel), channel, version))
    index = (ROOT / "site/index.html").read_text(encoding="utf-8")
    if versions:
        _, _, channel, version = max(versions)
        label = f"v{version} · {channel.capitalize()}"
        href = f"https://github.com/MrScarl3t/picoscreen/releases/tag/v{version}"
        if doc_url := manifests[channel].get("release_notes_url"):
            url = urlparse(doc_url)
            if url.scheme == "https" and url.netloc == "github.com" and re.fullmatch(
                r"/MrScarl3t/picoscreen/releases/tag/(?:v[0-9.]+|nightly|beta|stable)", url.path,
                re.IGNORECASE,
            ):
                href = f"https://github.com{url.path}"
    else:
        label = "Browse releases"
        href = "https://github.com/MrScarl3t/picoscreen/releases"
    (output / "index.html").write_text(index.replace("{{latest_label}}", label)
                                      .replace("{{latest_url}}", href)
                                      .replace("{{native_hidden}}", "" if has_web_demo else "hidden"),
                                      encoding="utf-8")
    for filename in SITE_ASSETS:
        shutil.copyfile(ROOT / "site" / filename, output / filename)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--channel", choices=CHANNELS, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--sha256sums", type=Path, required=True)
    parser.add_argument("--web-demo", type=Path)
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
    manifests = {args.channel: doc}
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
                manifests[channel] = previous_doc
                shutil.copyfile(manifest, channels / manifest.name)
                shutil.copyfile(checksums, channels / checksums.name)
    shutil.copyfile(args.manifest, channels / f"{args.channel}.json")
    shutil.copyfile(args.sha256sums, channels / expected)
    shutil.copyfile(ROOT / "packaging/get-picoscreen.sh",
                    args.output / "get-picoscreen.sh")
    try:
        has_web_demo = stage_web_demo(args.output, args.web_demo, args.previous)
    except ValueError as error:
        parser.error(str(error))
    stage_site(args.output, manifests, has_web_demo)


if __name__ == "__main__":
    main()
