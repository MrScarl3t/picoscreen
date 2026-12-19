import json
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/stage-release-pages.py"


def stage(root, channel, previous=None):
    manifest = root / f"{channel}.json"
    manifest.write_text(json.dumps({"channel": channel, "sha256sums_url":
                                    f"https://example.test/channels/{channel}-SHA256SUMS"}))
    sums = root / f"{channel}.sums"
    sums.write_text(f"{channel} checksums\n")
    output = root / f"out-{channel}"
    cmd = [sys.executable, str(SCRIPT), "--output", str(output), "--channel", channel,
           "--manifest", str(manifest), "--sha256sums", str(sums)]
    if previous:
        cmd += ["--previous", str(previous)]
    subprocess.run(cmd, check=True)
    return output


def test_staging():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        first = stage(root, "stable")
        assert (first / "channels/stable.json").exists()
        assert not (first / "channels/beta.json").exists()
        second = stage(root, "beta", first)
        assert (second / "channels/stable.json").read_bytes() == (first / "channels/stable.json").read_bytes()
        assert (second / "channels/stable-SHA256SUMS").read_bytes() == (first / "channels/stable-SHA256SUMS").read_bytes()
        assert (second / "channels/beta.json").exists()
        assert (second / "get-picoscreen.sh").exists()
        (second / "channels/stable-SHA256SUMS").unlink()
        try:
            stage(root, "nightly", second)
        except subprocess.CalledProcessError:
            pass
        else:
            raise AssertionError("incomplete previous channel accepted")


if __name__ == "__main__":
    test_staging()
    print("ok - initial and sequential Pages staging")
