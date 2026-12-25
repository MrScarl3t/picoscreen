import json
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/stage-release-pages.py"


def stage(root, channel, previous=None, version="0.0.9", release_notes_url=None, web_demo=None):
    root.mkdir(exist_ok=True)
    manifest = root / f"{channel}.json"
    manifest.write_text(json.dumps({
        "channel": channel,
        "version": version,
        "release_notes_url": release_notes_url,
        "sha256sums_url": f"https://example.test/channels/{channel}-SHA256SUMS",
    }))
    sums = root / f"{channel}.sums"
    sums.write_text(f"{channel} checksums\n")
    output = root / f"out-{channel}"
    cmd = [sys.executable, str(SCRIPT), "--output", str(output), "--channel", channel,
           "--manifest", str(manifest), "--sha256sums", str(sums)]
    if previous:
        cmd += ["--previous", str(previous)]
    if web_demo:
        cmd += ["--web-demo", str(web_demo)]
    subprocess.run(cmd, check=True)
    return output


def test_staging():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        first = stage(root, "stable")
        assert "v0.0.9 · Stable" in (first / "index.html").read_text()
        assert (first / "channels/stable.json").exists()
        assert not (first / "channels/beta.json").exists()
        second = stage(root, "beta", first, "0.0.10")
        assert (second / "channels/stable.json").read_bytes() == (first / "channels/stable.json").read_bytes()
        assert (second / "channels/stable-SHA256SUMS").read_bytes() == (first / "channels/stable-SHA256SUMS").read_bytes()
        assert (second / "channels/beta.json").exists()
        assert (second / "get-picoscreen.sh").exists()
        index = (second / "index.html").read_text()
        assert "v0.0.10 · Beta" in index
        assert "/releases/tag/v0.0.10" in index
        for asset in ("site.js", "site.css", "benchy.json"):
            assert (second / asset).read_bytes() == (SCRIPT.parents[1] / "site" / asset).read_bytes()
        layers = json.loads((second / "benchy.json").read_text())
        assert len(layers) == 200 and layers[0]["z"] == 0.24 and layers[-1]["z"] == 48
        assert all(layer["paths"] and all(len(p) >= 4 and len(p) % 2 == 0 for p in layer["paths"])
                   for layer in layers)
        (second / "channels/stable-SHA256SUMS").unlink()
        try:
            stage(root, "nightly", second)
        except subprocess.CalledProcessError:
            pass
        else:
            raise AssertionError("incomplete previous channel accepted")
        (second / "channels/stable-SHA256SUMS").write_bytes(
            (first / "channels/stable-SHA256SUMS").read_bytes()
        )
        third = stage(root / "third", "nightly", second, "0.0.8")
        assert "v0.0.10 · Beta" in (third / "index.html").read_text()


def test_legacy_nightly_release():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        url = "https://github.com/MrScarl3t/picoscreen/releases/tag/nightly"
        release = stage(root, "nightly", version="0.0.1", release_notes_url=url)
        index = (release / "index.html").read_text()
        assert "v0.0.1 · Nightly" in index and url in index


def test_web_embed():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        build = root / "web"
        build.mkdir()
        for filename in ("picoscreen-web.js", "picoscreen-web.wasm"):
            (build / filename).write_bytes(b"demo")
        stable = stage(root, "stable", web_demo=build)
        embed = stable / "embed.html"
        assert embed.read_bytes() == (SCRIPT.parents[1] / "site/embed.html").read_bytes()
        nightly = stage(root, "nightly", stable)
        assert (nightly / "embed.html").read_bytes() == embed.read_bytes()
        embed.unlink()
        beta = stage(root, "beta", stable)
        assert (beta / "native.html").exists()
        assert not (beta / "embed.html").exists()


def test_untrusted_release_notes_url():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        for url in ("https://evil.test/releases/tag/v0.0.9",
                    "javascript:alert(1)",
                    "https://github.com/attacker/picoscreen/releases/tag/v0.0.9"):
            release = stage(root / str(abs(hash(url))), "stable", release_notes_url=url)
            index = (release / "index.html").read_text()
            assert "v0.0.9 · Stable" in index
            assert "https://github.com/MrScarl3t/picoscreen/releases/tag/v0.0.9" in index
            assert url not in index


def test_invalid_manifest_and_previous_channel():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        first = stage(root, "stable")
        bad_channel = {"channel": "beta", "version": "0.0.9",
                       "sha256sums_url": "https://example.test/channels/stable-SHA256SUMS"}
        manifest = root / "bad-channel.json"
        manifest.write_text(json.dumps(bad_channel))
        sums = root / "bad-channel.sums"
        sums.write_text("checksums\n")
        command = [sys.executable, str(SCRIPT), "--output", str(root / "bad-out"),
                   "--channel", "stable", "--manifest", str(manifest), "--sha256sums", str(sums)]
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode != 0 and "manifest channel mismatch" in result.stderr
        for url in ("http://example.test/channels/stable-SHA256SUMS",
                    "https://example.test/channels/wrong.txt",
                    ""):
            bad_channel.update(channel="stable", sha256sums_url=url)
            manifest.write_text(json.dumps(bad_channel))
            result = subprocess.run(command, capture_output=True, text=True)
            assert result.returncode != 0 and "invalid manifest checksum URL" in result.stderr
        previous = root / "bad-previous"
        (previous / "channels").mkdir(parents=True)
        (previous / "channels/stable.json").write_text(json.dumps(dict(bad_channel, channel="beta")))
        (previous / "channels/stable-SHA256SUMS").write_text("checksums\n")
        good = {"channel": "nightly", "version": "0.0.10",
                "sha256sums_url": "https://example.test/channels/nightly-SHA256SUMS"}
        manifest.write_text(json.dumps(good))
        command = [sys.executable, str(SCRIPT), "--output", str(root / "prev-out"),
                   "--channel", "nightly", "--manifest", str(manifest),
                   "--sha256sums", str(sums), "--previous", str(previous)]
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode != 0 and "invalid previous channel: stable" in result.stderr
        assert (first / "channels/stable.json").exists()


if __name__ == "__main__":
    test_staging()
    test_legacy_nightly_release()
    test_web_embed()
    test_untrusted_release_notes_url()
    test_invalid_manifest_and_previous_channel()
    print("ok - initial and sequential Pages staging")
