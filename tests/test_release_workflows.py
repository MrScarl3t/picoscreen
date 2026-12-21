#!/usr/bin/env python3
"""Offline checks for manual release and Pages recovery workflow guards."""
import io
import os
from pathlib import Path
import runpy
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent
RELEASE = (ROOT / ".github/workflows/release.yml").read_text()
RECOVER = (ROOT / ".github/workflows/recover-pages.yml").read_text()
NIGHTLY = (ROOT / ".github/workflows/nightly.yml").read_text()


class WorkflowChecks(unittest.TestCase):
    def test_nightly_contract(self):
        for item in ("schedule:", "0 3 * * *", "workflow_dispatch:",
                     "needs.check.outputs.build == 'true'", "refs/tags/nightly",
                     "armv7, aarch64, mipsel, x86_64", "full-custom",
                     "len(files)==48", "SHA256SUMS", "sbom.cdx.json",
                     "stage-release-pages.py", "--channel nightly",
                     "--prerelease", "actions/deploy-pages@"):
            self.assertIn(item, NIGHTLY)
        self.assertIn("options: [stable, beta]", RELEASE)

    def test_manual_only_and_permissions(self):
        for workflow in (RELEASE, RECOVER):
            events = workflow.split("on:\n", 1)[1].split("\npermissions:", 1)[0]
            self.assertIn("workflow_dispatch:", events)
            for event in ("push:", "pull_request:", "schedule:"):
                self.assertNotIn(event, events)
            self.assertIn("contents: read", workflow)
            self.assertIn('refs/heads/main', workflow)
            self.assertIn("group: picoscreen-release", workflow)
        self.assertIn("contents: write", RELEASE)
        self.assertNotIn("contents: write", RECOVER)

    def test_release_validation_guards(self):
        for guard in ("len(files)==48", "len(names)==len(set(names))",
                      "generate-release-manifest.py", "--draft", "--verify-tag",
                      'digest(p)==digest(remote/p.name)', 'sort_by(.published_at, .id)',
                      'select(.tag_name == $tag and .draft == true)'):
            self.assertIn(guard, RELEASE)
        for guard in ("merge-base --is-ancestor", "sha256sum --check --status",
                      'sort_by(.published_at, .id)', 'd.get("channel")==c'):
            self.assertIn(guard, RECOVER)

    def test_public_printer_endpoints(self):
        violates = runpy.run_path(str(ROOT / "scripts/check-source-policy.py"))[
            "public_endpoint_violations"
        ]
        subnet = ".".join(("192", "168", "4"))
        for value in (subnet + ".12", "." + str(145), "printer" + ":7125",
                      "lab-printer" + ".local:8080", "10.1.2.3" + ":7125"):
            self.assertTrue(violates(f"'{value}'"))
        for value in ("127.0.0.1:7125", ".".join(("192", "0", "2", "141")) + ":7125",
                      "198.51.100.10:7125", "203.0.113.17:7125", "v0.0.145",
                      "oklch(59.6% 0.145 163.225)", "Creality K1 Max"):
            self.assertFalse(violates(f"'{value}'"))

    def test_recovery_extraction_rejects_bad_entries(self):
        command = next(line.strip() for line in RECOVER.splitlines()
                       if line.strip().startswith("python3 -c 'import pathlib,tarfile;"))
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / "pages").mkdir()
            def run(entries):
                with tarfile.open(directory / "state.tar.gz", "w:gz") as archive:
                    for name, kind in entries:
                        member = tarfile.TarInfo(name)
                        member.type = kind
                        if kind == tarfile.REGTYPE:
                            member.size = 1
                            archive.addfile(member, io.BytesIO(b"x"))
                        else:
                            member.linkname = "index.html"
                            archive.addfile(member)
                return subprocess.run(command, cwd=directory, shell=True,
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
            self.assertEqual(run([("index.html", tarfile.REGTYPE)]), 0)
            self.assertNotEqual(run([("../escape", tarfile.REGTYPE)]), 0)
            self.assertNotEqual(run([("other.html", tarfile.REGTYPE)]), 0)
            self.assertNotEqual(run([("index.html", tarfile.SYMTYPE)]), 0)
            self.assertNotEqual(run([("index.html", tarfile.REGTYPE),
                                     ("index.html", tarfile.REGTYPE)]), 0)


if __name__ == "__main__":
    unittest.main()
