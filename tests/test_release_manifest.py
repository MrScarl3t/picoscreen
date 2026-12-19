import hashlib, json, subprocess, sys, tarfile, tempfile
from pathlib import Path

ISAS = ("armv7", "aarch64", "mipsel", "x86_64")
TIERS = ("ultra-eco", "eco", "balanced", "pro", "full", "full-custom")

def test_complete_matrix_and_reject_missing():
    with tempfile.TemporaryDirectory() as td:
        root = Path(td); version = "0.0.2"; commit = "a" * 40; sums = []
        for isa in ISAS:
            for tier in TIERS:
                stem = f"picoscreen-{version}-{isa}-{tier}"
                info = root / stem; info.mkdir()
                binary = b"fixture executable"
                (info / "picoscreen").write_bytes(binary)
                (info / "picoscreen").chmod(0o755)
                identity = f"version={version}\ncommit={commit}\nisa={isa}\ntier={tier}\nbinary_sha256={hashlib.sha256(binary).hexdigest()}\n"
                (info / "BUILD-INFO").write_text(identity)
                tar = root / f"{stem}.tar.gz"; z = root / f"picoscreen-{isa}-{tier}.zip"
                with tarfile.open(tar, "w:gz") as archive: archive.add(info, arcname=stem)
                import zipfile
                with zipfile.ZipFile(z, "w") as archive:
                    archive.writestr("release_info.json", json.dumps({"project_name":"picoscreen", "project_owner":"MrScarl3t", "asset_name": f"picoscreen-{isa}-{tier}.zip", "version": "v0.0.2"}))
                    archive.writestr("bin/BUILD-INFO", identity)
                    entry = zipfile.ZipInfo("bin/picoscreen"); entry.external_attr = 0o100755 << 16
                    archive.writestr(entry, binary)
                for path in (tar, z): sums.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}")
        (root / "SHA256SUMS").write_text("\n".join(sums) + "\n")
        out = root / "stable.json"
        args=["python3", "scripts/generate-release-manifest.py", "--release-root", str(root), "--channel", "stable", "--output", str(out), "--published-utc", "2026-01-01T00:00:00Z", "--release-notes-url", "https://example.test/notes", "--installer-url", "https://example.test/install", "--asset-base-url", "https://example.test/assets", "--sha256sums-url", "https://example.test/SHA256SUMS"]
        subprocess.run(args, check=True)
        doc = json.loads(out.read_text()); assert len(doc["artifacts"]) == 4; assert doc["version"] == version
        if len(sys.argv) > 1:
            subprocess.run([sys.argv[1], str(out)], check=True)
        (root / "SHA256SUMS").write_text("\n".join(sums[:-1]) + "\n")
        assert subprocess.run(args).returncode
        def rejected():
            assert subprocess.run(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode != 0
        sums_file = root / "SHA256SUMS"
        sums_file.write_text("\n".join(sums + [sums[0]]) + "\n")
        rejected()
        sums_file.write_text("\n".join(sums) + "\n")
        target = root / "picoscreen-armv7-balanced.zip"
        original = target.read_bytes()
        target.write_bytes(original + b"corrupt")
        rejected()
        target.write_bytes(original)
        invalid_url_args = args.copy()
        invalid_url_args[invalid_url_args.index("--asset-base-url") + 1] = "https://user:password@example.test/assets"
        assert subprocess.run(invalid_url_args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode != 0
        import zipfile
        with zipfile.ZipFile(target, "w") as archive:
            archive.writestr("bin/BUILD-INFO", f"version={version}\ncommit={commit}\nisa=mipsel\ntier=balanced\n")
            archive.writestr("release_info.json", json.dumps({"project_name": "picoscreen", "project_owner": "MrScarl3t", "asset_name": target.name, "version": f"v{version}"}))
        replacement = hashlib.sha256(target.read_bytes()).hexdigest()
        sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
        rejected()
        target.write_bytes(original)
        def altered_zip(change):
            target.write_bytes(original)
            with zipfile.ZipFile(target) as source:
                members = [(item, source.read(item)) for item in source.infolist()]
            with zipfile.ZipFile(target, "w") as archive:
                for item, data in members:
                    if change == "missing" and item.filename == "bin/picoscreen":
                        continue
                    if item.filename == "bin/picoscreen":
                        if change == "nonexec": item.external_attr = 0o100644 << 16
                        if change == "digest": data = b"different"
                    if change == "duplicate_json" and item.filename == "release_info.json":
                        data = data.replace(b'{', b'{"version":"v0.0.2",', 1)
                    archive.writestr(item, data)
            replacement = hashlib.sha256(target.read_bytes()).hexdigest()
            sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
            rejected()
        for scenario in ("missing", "nonexec", "digest", "duplicate_json"):
            altered_zip(scenario)
        target.write_bytes(original)
        with zipfile.ZipFile(target, "a") as archive:
            archive.writestr("../escape", "bad")
        replacement = hashlib.sha256(target.read_bytes()).hexdigest()
        sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
        rejected()
        target.write_bytes(original)
        with zipfile.ZipFile(target, "a") as archive:
            archive.writestr("bin/./picoscreen", "replacement")
        replacement = hashlib.sha256(target.read_bytes()).hexdigest()
        sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
        rejected()
        target.write_bytes(original)
        for conflict in ("bin/picoscreen/", "bin/picoscreen/child"):
            target.write_bytes(original)
            with zipfile.ZipFile(target, "a") as archive:
                archive.writestr(conflict, "bad")
            replacement = hashlib.sha256(target.read_bytes()).hexdigest()
            sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
            rejected()
        target.write_bytes(original)
        with zipfile.ZipFile(target, "a") as archive:
            archive.writestr("bin/BUILD-INFO", "duplicate")
        replacement = hashlib.sha256(target.read_bytes()).hexdigest()
        sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
        rejected()
        with zipfile.ZipFile(target, "w") as archive:
            archive.writestr("bin/BUILD-INFO", "x" * 65537)
            archive.writestr("release_info.json", "{}")
        replacement = hashlib.sha256(target.read_bytes()).hexdigest()
        sums_file.write_text("\n".join(replacement + line[64:] if line.endswith(target.name) else line for line in sums) + "\n")
        rejected()

if __name__ == "__main__":
    test_complete_matrix_and_reject_missing()
    print("ok - release manifest matrix")
