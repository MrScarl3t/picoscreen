#!/bin/sh
# Offline detached-helper preflight tests. All Moonraker replies are local fixtures.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
helper=$root/packaging/picoscreen-self-update.sh
sh -n "$helper"
exec python3 -I - "$root" <<'PY'
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tarfile
import threading
import time


ROOT = Path(sys.argv[1])
PACKAGING = ROOT / "packaging"
HELPER_SOURCE = subprocess.check_output(["python3", str(ROOT / "scripts/generate-update-helper.py")])


class Fixture(BaseHTTPRequestHandler):
    def do_GET(self):
        assert self.path == "/printer/objects/query?webhooks=state&print_stats=state"
        assert self.headers["Cache-Control"] == "no-cache"
        self.server.calls += 1
        if self.server.deny_policy_at == self.server.calls:
            self.server.policy.write_bytes(self.server.replacement_policy)
        if self.server.delay:
            time.sleep(self.server.delay)
        reply = (state("printing") if self.server.print_at == self.server.calls
                 else self.server.reply)
        self.send_response(self.server.code)
        self.send_header("Content-Length", str(len(reply)))
        self.end_headers()
        try:
            self.wfile.write(reply)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, _format, *_args):
        pass


def state(print_state, firmware_state="ready"):
    return json.dumps({"result": {"status": {"print_stats": {"state": print_state},
                                             "webhooks": {"state": firmware_state}}}}).encode()


def fixture_downloads(release, binary=b"next binary", installer=b"exit 97\n",
                      channel="stable", isa="armv7", tier="balanced",
                      version="0.0.2", updater_scripts=None):
    base = "https://example.invalid/"
    commit = "a" * 40
    stem = f"picoscreen-{version}-{isa}-{tier}"
    archive = release / (stem + ".tar.gz")
    files = {"picoscreen": binary,
             "config/picoscreen.cfg.example": b"[connection]\nmoonraker_url: http://127.0.0.1:7125\n",
             "config/layout.toml": b"next layout", "install.sh": installer}
    if updater_scripts is None:
        updater_scripts = {"get-picoscreen.sh": (PACKAGING / "get-picoscreen.sh").read_bytes(),
                           "picoscreen-self-update.sh": HELPER_SOURCE}
    files.update(updater_scripts)
    identity = ["version=" + version, "commit=" + commit, f"isa={isa}", f"tier={tier}"]
    for key, path in (("binary_sha256", "picoscreen"),
                      ("config_sha256", "config/picoscreen.cfg.example"),
                      ("layout_sha256", "config/layout.toml")):
        identity.append(key + "=" + hashlib.sha256(files[path]).hexdigest())
    files["BUILD-INFO"] = ("\n".join(identity) + "\n").encode()
    with tarfile.open(archive, "w:gz") as tar:
        for name, body in files.items():
            member = tarfile.TarInfo(stem + "/" + name)
            member.size = len(body)
            tar.addfile(member, io.BytesIO(body))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    artifact = {"tar_url": base + archive.name, "sha256": digest,
                "size_bytes": archive.stat().st_size, "zip_url": base + f"picoscreen-{isa}-{tier}.zip",
                "zip_sha256": "c" * 64, "zip_size_bytes": 100}
    manifest = {"channel": channel, "version": version,
                "tag": "nightly" if channel == "nightly" else "v" + version, "commit": commit,
                "published_utc": "2026-01-01T00:00:00Z", "release_notes_url": base + "notes",
                "installer_url": base + "get-picoscreen.sh", "sha256sums_url": base + "SHA256SUMS",
                "artifacts": {isa: {tier: artifact}}}
    (release / (channel + ".json")).write_text(json.dumps(manifest))
    (release / "SHA256SUMS").write_text(digest + "  " + archive.name + "\n")
    curl = release / "curl"
    curl.write_text("""#!/bin/sh
if [ -n "${PS_TEST_STAGE_ROOT:-}" ]; then
    for stage in "$PS_TEST_STAGE_ROOT"/picoscreen-install.*; do
        [ -d "$stage" ] || exit 98
    done
fi
while [ "$#" -gt 1 ]; do shift; done
cat "$PS_TEST_RELEASE/${1##*/}"
""")
    curl.chmod(0o755)
    return base + channel + ".json", digest, archive


SLEEP_FIXTURES = ()


def build_sleep_fixtures(work_dir):
    src = work_dir / "fixture.c"
    bins = []
    for seconds in (1, 2, 3):
        src.write_text(f"#include <unistd.h>\nint main(void) {{ for (;;) sleep({seconds}); }}\n")
        out = work_dir / f"fixture-sleep-{seconds}"
        subprocess.run(["cc", str(src), "-o", str(out)], check=True)
        bins.append(out)
    return tuple(bins)


def guarded_transaction(server, fail_health=False, print_race=False, policy_race=None,
                        fail_publish=False, fail_service=False, optional_policy=False,
                        legacy_rollback=False, nightly_isa=None, successive=False,
                        legacy_init=False, invalid_lock_race=False):
    channel = "nightly" if nightly_isa else "stable"
    isa = nightly_isa or "armv7"
    tier = "full" if nightly_isa else "balanced"
    old_version = "0.0.2" if nightly_isa else "0.0.1"
    old_commit = "b" * 40 if nightly_isa else "a" * 40
    root = PACKAGING
    with tempfile.TemporaryDirectory() as work:
        tree = Path(work)
        prefix, release = tree / "installed", tree / "release"
        binary, info = prefix / "bin/picoscreen", prefix / "bin/BUILD-INFO"
        pidfile, init = tree / "picoscreen.pid", tree / "init"
        policy = prefix / "etc/picoscreen/policy.cfg"
        config, layout = policy.with_name("picoscreen.cfg"), policy.with_name("layout.toml")
        binary.parent.mkdir(parents=True)
        policy.parent.mkdir(parents=True)
        release.mkdir()
        config.write_bytes(b"keep this configuration\n")
        layout.write_bytes(b"keep this layout\n")
        policy.write_bytes(b"[policy]\nallow_updates_ui = true\n")
        shutil.copyfile(SLEEP_FIXTURES[0], binary)
        binary.chmod(0o755)
        next_binary = tree / "next"
        shutil.copyfile(SLEEP_FIXTURES[1], next_binary)
        next_binary.chmod(0o755)
        old_bytes = binary.read_bytes()
        old_sha = hashlib.sha256(old_bytes).hexdigest()
        info.write_text(f"version={old_version}\ncommit={old_commit}\nisa={isa}\ntier={tier}\n"
                        f"binary_sha256={old_sha}\n")
        helper = binary.with_name("picoscreen-self-update.sh")
        digest_calls = tree / "digest-calls"
        helper.write_text(HELPER_SOURCE.decode()
                          .replace('Path("/etc/init.d/picoscreen")', f"Path({str(init)!r})")
                          .replace('Path("/var/run/picoscreen.pid")', f"Path({str(pidfile)!r})")
                          .replace('Path("/proc/1/comm").read_text().strip()', '"fixture-init"')
                          .replace('Path("/etc/picoscreen/policy.cfg")',
                                   f"Path({str(tree / 'global-policy.cfg')!r})")
                          .replace("def executable_digest(pid):\n",
                                   f"def executable_digest(pid):\n"
                                   f"    with open({str(digest_calls)!r}, 'a') as calls:\n"
                                   "        print(pid, file=calls)\n"))
        helper.chmod(0o755)
        getter = helper.with_name("get-picoscreen.sh")
        getter.write_bytes((root / getter.name).read_bytes())
        old_scripts = {script.name: script.read_bytes() for script in (getter, helper)}
        new_scripts = {name: body + b"\n# updater version 0.0.2 fixture\n"
                       for name, body in old_scripts.items()}
        init.write_text("""#!/bin/sh
set -eu
if [ "$1" = supports-policy ]; then
    printf '%s\\n' 'PICOSCREEN_POLICY'
    exit 0
fi
[ "$1" = restart ]
kill "$(cat "$PICOSCREEN_PIDFILE")" 2>/dev/null || true
binary=$PICOSCREEN_PREFIX/bin/picoscreen
if [ -f "$(dirname "$PICOSCREEN_PIDFILE")/fail-service" ] &&
    grep -qx version=0.0.2 "$PICOSCREEN_PREFIX/bin/BUILD-INFO"; then
    printf '[policy]\\nallow_updates_ui = false\\n' > "$PICOSCREEN_POLICY"
    rm "$PICOSCREEN_PIDFILE"
    exit 1
fi
set -- --config "$PICOSCREEN_CONFIG" --layout "$PICOSCREEN_PREFIX/etc/picoscreen/layout.toml" \\
    --url "$PICOSCREEN_URL" --fb "$PICOSCREEN_FB"
[ -z "${PICOSCREEN_POLICY:-}" ] || set -- "$@" --policy "$PICOSCREEN_POLICY"
"$binary" "$@" </dev/null >/dev/null 2>&1 &
pid=$!
printf '%s\n' "$pid" > "$PICOSCREEN_PIDFILE"
if [ -f "$(dirname "$PICOSCREEN_PIDFILE")/fail-health" ] &&
    grep -qx version=0.0.2 "$PICOSCREEN_PREFIX/bin/BUILD-INFO"; then
    # A running correct binary without a completed frame must fail health.
    exit 0
fi
if [ -f "$(dirname "$PICOSCREEN_PIDFILE")/legacy-rollback" ] &&
    grep -qx version=0.0.1 "$PICOSCREEN_PREFIX/bin/BUILD-INFO"; then
    exit 0
fi
printf '%s\n' "$pid" > "$PICOSCREEN_PREFIX/bin/.picoscreen-install.lock/display-ready"
""")
        init.chmod(0o755)
        if legacy_init:
            init.write_text(init.read_text().replace("'PICOSCREEN_POLICY'", "'unsupported'"))
        if fail_health:
            (tree / "fail-health").touch()
        if legacy_rollback:
            (tree / "legacy-rollback").touch()
        if fail_service:
            (tree / "fail-service").touch()
        launch = [str(binary), "--config", str(config), "--layout", str(layout),
                  "--url", "http://127.0.0.1:" + str(server.server_port), "--fb", "/dev/fb0"]
        if not optional_policy:
            launch.extend(["--policy", str(policy)])
        current = subprocess.Popen(launch)
        pidfile.write_text(str(current.pid))
        url, digest, _ = fixture_downloads(release, next_binary.read_bytes(),
                                           (root / "install.sh").read_bytes(), channel, isa, tier,
                                           updater_scripts=new_scripts)
        env = dict(os.environ, PATH=str(release) + ":" + os.environ["PATH"],
                   PS_TEST_RELEASE=str(release), PS_TEST_STAGE_ROOT=str(binary.parent))
        confirmed = str(time.monotonic_ns() // 1_000_000)
        try:
            mode = "--apply" if fail_health or print_race or fail_service or legacy_init else "--launch"
            if print_race:
                server.print_at = server.calls + 5
            if policy_race is not None:
                server.policy = policy
                server.deny_policy_at = server.calls + policy_race
                if invalid_lock_race:
                    server.replacement_policy = b"[policy]\nlock_settings = unknown_child_setting\n"
            selector = "?" + str(policy) if optional_policy else str(policy)
            if optional_policy:
                policy.unlink()
            command = ["sh", str(helper), mode, str(prefix), selector, str(server.server_port),
                       confirmed, channel, isa, tier, "0.0.2", "a" * 40, digest, url,
                       "known"]
            log_path = binary.with_name("picoscreen-self-update.log")
            job_lock = binary.with_name(".picoscreen-self-update.lock")
            if successive:
                waiting = tree / "worker-waiting"
                proceed = tree / "worker-proceed"
                insertion = "        with log:\n"
                helper.write_text(helper.read_text().replace(insertion, insertion +
                    f"            Path({str(waiting)!r}).touch()\n"
                    "            deadline = time.monotonic() + 2\n"
                    f"            while not Path({str(proceed)!r}).exists() and time.monotonic() < deadline:\n"
                    "                time.sleep(0.01)\n", 1))
                launcher = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                            env=env)
                for attempt in range(200):
                    if waiting.exists() or launcher.poll() is not None:
                        break
                    time.sleep(0.01)
                try:
                    assert waiting.exists() and job_lock.is_dir() and launcher.poll() is None
                finally:
                    launcher.kill()
                    launcher.wait(timeout=5)
                    proceed.touch()
                for attempt in range(200):
                    if not job_lock.exists():
                        break
                    time.sleep(0.01)
                assert not job_lock.exists() and not log_path.exists()
                assert binary.read_bytes() == old_bytes and int(pidfile.read_text()) == current.pid
                helper.write_bytes(old_scripts[helper.name])
            if fail_publish:
                log_path.mkdir()
                log_path = binary.with_name("picoscreen-self-update.failed.log")
            elif not fail_health and not print_race and policy_race is None and not fail_service:
                job_lock.mkdir()
                refused = subprocess.run(command, capture_output=True, text=True, timeout=5, env=env)
                assert refused.returncode != 0 and "another self-update is running" in refused.stderr, refused
                assert "installation pending" not in refused.stdout and not log_path.exists()
                job_lock.rmdir()
            upgraded = subprocess.run(command, capture_output=True, text=True, timeout=30, env=env)
            for attempt in range(150):
                if log_path.is_file() and not job_lock.exists():
                    break
                time.sleep(0.1)
            log = log_path.read_text()
            assert not job_lock.exists(), upgraded
            assert config.read_bytes() == b"keep this configuration\n", upgraded
            assert layout.read_bytes() == b"keep this layout\n", upgraded
            assert not (binary.parent / ".picoscreen-install.lock").exists(), upgraded
            assert not list(binary.parent.glob("picoscreen-install.*")), upgraded
            if legacy_init:
                assert upgraded.returncode != 0
                assert "init service does not support an explicit OEM policy" in log
                assert binary.read_bytes() == old_bytes and int(pidfile.read_text()) == current.pid
            elif fail_service:
                assert upgraded.returncode != 0
                assert "previous build restored on disk; PicoScreen service recovery requires attention" in log
                assert "updates disabled by OEM policy" in log
                assert binary.read_bytes() == old_bytes and "version=0.0.1\n" in info.read_text()
                assert not pidfile.exists()
                assert current.wait(timeout=5) != 0
            elif legacy_rollback:
                assert upgraded.returncode != 0
                assert "previous build restored on disk; PicoScreen service recovery requires attention" in log
                assert "previous executable is live; restored display readiness could not be verified" in log
                assert binary.read_bytes() == old_bytes
                assert int(pidfile.read_text()) != current.pid
            elif fail_health or print_race:
                assert upgraded.returncode != 0 and "restored previous build and service" in log, log
                assert binary.read_bytes() == old_bytes
                assert "version=0.0.1\n" in info.read_text()
                if fail_health:
                    assert "did not confirm display readiness" in log, log
                if print_race:
                    assert "printer busy or state unknown" in log
                    assert int(pidfile.read_text()) == current.pid
            elif policy_race is not None:
                assert upgraded.returncode == 0 and "installation pending" in upgraded.stdout
                expected_error = ("invalid OEM policy lock setting" if invalid_lock_race
                                  else "updates disabled by OEM policy")
                assert expected_error in log and "result_exit_code=1" in log, log
                assert binary.read_bytes() == old_bytes
                assert int(pidfile.read_text()) == current.pid
                if policy_race == 6:
                    assert "restored previous build and service" in log
            else:
                assert upgraded.returncode == 0, log
                assert "result_exit_code=0" in log
                if fail_publish:
                    assert "result_recording_error=" in log
                assert binary.read_bytes() == next_binary.read_bytes()
                assert binary.with_name("picoscreen.bak").read_bytes() == old_bytes
                assert "version=0.0.2\n" in info.read_text()
                assert "commit=" + "a" * 40 + "\n" in info.read_text()
                assert f"isa={isa}\ntier={tier}\n" in info.read_text()
                assert digest_calls.read_text().splitlines().count(pidfile.read_text().strip()) == 1
            wanted_scripts = new_scripts if binary.read_bytes() == next_binary.read_bytes() else old_scripts
            for script in (getter, helper):
                assert script.read_bytes() == wanted_scripts[script.name]
            if successive:
                newest_binary = tree / "newest"
                shutil.copyfile(SLEEP_FIXTURES[2], newest_binary)
                newest_binary.chmod(0o755)
                newest_scripts = {name: body + b"\n# updater version 0.0.3 fixture\n"
                                  for name, body in old_scripts.items()}
                url, digest, _ = fixture_downloads(release, newest_binary.read_bytes(),
                                                   (root / "install.sh").read_bytes(),
                                                   version="0.0.3", updater_scripts=newest_scripts)
                mv = release / "mv"
                mv.write_text("""#!/bin/sh
case "$2" in */picoscreen-self-update.sh.new.*) exit 1 ;; esac
exec /bin/mv "$@"
""")
                mv.chmod(0o755)
                result = subprocess.run(["sh", str(helper), "--apply", str(prefix), selector,
                                         str(server.server_port), str(time.monotonic_ns() // 1_000_000),
                                         channel, isa, tier, "0.0.3", "a" * 40, digest, url, "known"],
                                        capture_output=True, text=True, timeout=30, env=env)
                log = log_path.read_text()
                assert result.returncode != 0 and "restored previous build and service" in log, log
                assert "failed to replace" in log and helper.name in log, log
                assert binary.read_bytes() == next_binary.read_bytes()
                assert "version=0.0.2\n" in info.read_text()
                assert binary.with_name("picoscreen.bak").read_bytes() == old_bytes
                for script in (getter, helper):
                    assert script.read_bytes() == new_scripts[script.name]
        finally:
            server.print_at = None
            server.deny_policy_at = None
            server.replacement_policy = b"[policy]\nallow_updates_ui = false\n"
            updated_pid = int(pidfile.read_text()) if pidfile.exists() else current.pid
            if updated_pid != current.pid:
                try:
                    os.kill(updated_pid, 15)
                except ProcessLookupError:
                    pass
            current.terminate()
            current.wait(timeout=5)


def init_policy_argument(tree):
    root = PACKAGING
    daemon = tree / "bin/picoscreen"
    daemon.parent.mkdir(parents=True)
    daemon.touch(mode=0o755)
    calls = tree / "calls"
    start_stop_daemon = tree / "start-stop-daemon"
    start_stop_daemon.write_text(f'#!/bin/sh\nprintf "%s\\n" "$@" >"{calls}"\n')
    start_stop_daemon.chmod(0o755)
    init = tree / "picoscreen.initd"
    init.write_text((root / init.name).read_text().replace("/var/run/gui.pid", str(tree / "gui.pid")))
    assert subprocess.check_output(["sh", str(init), "supports-policy"]) == b"PICOSCREEN_POLICY\n"
    policy = tree / "custom policy.cfg"
    subprocess.run(["sh", str(init), "start"], check=True,
                   env=dict(os.environ, PATH=f"{tree}:{os.environ['PATH']}",
                            PICOSCREEN_PREFIX=str(tree), PICOSCREEN_POLICY=str(policy),
                            PICOSCREEN_PIDFILE=str(tree / "picoscreen.pid")))
    assert calls.read_text().splitlines()[-2:] == ["--policy", str(policy)]


with tempfile.TemporaryDirectory() as tmp:
    init_policy_argument(Path(tmp))

with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server, \
        tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryDirectory() as scripts:
    server.reply, server.code, server.calls, server.delay = state("standby"), 200, 0, 0
    server.print_at = None
    server.deny_policy_at = None
    server.replacement_policy = b"[policy]\nallow_updates_ui = false\n"
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    prefix = Path(tmp)
    rendered = Path(scripts) / "picoscreen-self-update.sh"
    rendered.write_bytes(HELPER_SOURCE)
    rendered.with_name("get-picoscreen.sh").write_bytes((PACKAGING / "get-picoscreen.sh").read_bytes())
    policy = prefix / "policy.cfg"
    policy.write_bytes(b"[policy]\nallow_updates_ui = true\n")
    binary = prefix / "picoscreen"
    binary.write_bytes(b"existing binary")

    def check(message, fetches=1, confirmed=None, digest="b" * 64, manifest=None, extra_env=None):
        before = server.calls
        if confirmed is None:
            confirmed = time.monotonic_ns() // 1_000_000
        args = ["sh", str(rendered), "--preflight", str(prefix), str(policy),
                str(server.server_port), str(confirmed), "stable", "armv7", "balanced",
                "0.0.2", "a" * 40, digest]
        if manifest is not None:
            args[2] = "--verify"
            args.append(manifest)
        result = subprocess.run(args, capture_output=True, text=True, timeout=8, env=extra_env)
        assert result.returncode == 1 and message in result.stderr, result
        assert server.calls - before == fetches, result
        assert binary.read_bytes() == b"existing binary"
        assert sorted(path.name for path in prefix.iterdir()) == ["picoscreen", "policy.cfg"]

    check("verified install and service transaction unavailable")
    for printing in ("printing", "paused", "error", "unknown", None):
        server.reply = state(printing)
        check("printer busy or state unknown")
    server.reply = state("standby", "shutdown")
    check("printer busy or state unknown")
    server.reply = b'{"result": {}, "result": {}}'
    check("duplicate Moonraker result field")
    server.reply = b"x" * 8193
    check("oversized or incomplete Moonraker response")
    server.code = 302
    check("Moonraker state unavailable")
    server.code, server.reply, server.delay = 200, state("standby"), 7
    check("Moonraker state query timed out")
    server.delay = 0
    check("confirmation expired", fetches=0, confirmed=time.monotonic_ns() // 1_000_000 + 1000)
    check("invalid confirmed release identity", fetches=0, digest="g" * 64)
    policy.write_bytes(b"[ policy ]\r\n allow_updates_ui : false\r\n")
    check("updates disabled by OEM policy", fetches=0)
    policy.write_bytes(b"[policy] trailing text\n")
    check("invalid OEM policy section", fetches=0)
    for bad_policy in (b"", b"[other]\nkey = true\n"):
        policy.write_bytes(bad_policy)
        check("missing OEM policy section", fetches=0)
    for bad_policy in (b"[policy]\nunknown = true\n", b"[policy]\nallow_terminal = typo\n"):
        policy.write_bytes(bad_policy)
        check("invalid OEM policy setting", fetches=0)
    policy.write_bytes(b"[policy]\nlock_settings = ui.performance_profile, performance_profile, camera\n")
    check("verified install and service transaction unavailable")
    policy.write_bytes(b"[policy]\nlock_settings = ui.profile, unknown_child_setting\n")
    check("invalid OEM policy lock setting", fetches=0)
    policy.write_bytes(b"[policy]\nallow_updates_ui = true\n")
    with tempfile.TemporaryDirectory() as policy_tree:
        tree = Path(policy_tree)
        helper = tree / "helper.sh"
        global_policy = tree / "global.cfg"
        candidate = tree / "candidate.cfg"
        helper.write_text(HELPER_SOURCE.decode().replace(
            'Path("/etc/picoscreen/policy.cfg")', f"Path({str(global_policy)!r})"))
        global_policy.write_bytes(b"[policy]\nallow_updates_ui = false\n")

        def verify_policy(selector, expected):
            now = str(time.monotonic_ns() // 1_000_000)
            result = subprocess.run(["sh", str(helper), "--preflight", str(prefix), selector,
                                     str(server.server_port), now, "stable", "armv7", "balanced",
                                     "0.0.2", "a" * 40, "b" * 64],
                                    text=True, capture_output=True, timeout=5)
            assert result.returncode == 1 and expected in result.stderr, result

        verify_policy(str(candidate), "No such file")
        verify_policy("?" + str(candidate), "updates disabled by OEM policy")
        candidate.write_bytes(b"[policy]\nallow_updates_ui = true\n")
        verify_policy("?" + str(candidate), "verified install and service transaction unavailable")
        verify_policy("?" + str(global_policy), "updates disabled by OEM policy")
        verify_policy("?relative.cfg", "invalid local path")
    with tempfile.TemporaryDirectory() as download_dir:
        url, digest, archive = fixture_downloads(Path(download_dir))
        env = dict(os.environ, PATH=download_dir + ":" + os.environ["PATH"],
                   PS_TEST_RELEASE=download_dir)
        check("verified install and service transaction unavailable", fetches=2, digest=digest,
              manifest=url, extra_env=env)
        check("confirmed release changed", manifest=url, extra_env=env)
        data = archive.read_bytes()
        archive.write_bytes(bytes([data[0] ^ 1]) + data[1:])
        check("archive digest mismatch", digest=digest, manifest=url, extra_env=env)
        root = PACKAGING
        fixture_downloads(Path(download_dir), installer=(root / "install.sh").read_bytes())
        seeded = Path(download_dir) / "seeded"
        subprocess.run(["sh", str(root / "get-picoscreen.sh"), "--prefix", str(seeded),
                        "--yes", "--isa", "armv7", "--tier", "balanced"],
                       env=env, check=True, stdout=subprocess.DEVNULL)
        for script in ("get-picoscreen.sh", "picoscreen-self-update.sh"):
            installed = seeded / "bin" / script
            assert os.access(installed, os.X_OK)
            expected = HELPER_SOURCE if script == rendered.name else (root / script).read_bytes()
            assert installed.read_bytes() == expected
        fixture_downloads(Path(download_dir), channel="nightly", tier="full")
        missing = subprocess.run(
            ["sh", str(root / "get-picoscreen.sh"), "--prefix", str(seeded),
             "--yes", "--channel", "nightly", "--isa", "mipsel", "--tier", "full"],
            env=env, capture_output=True, text=True, timeout=5)
        assert missing.returncode != 0 and "no artifact for mipsel full" in missing.stderr, missing
        assert (seeded / "bin/picoscreen").read_bytes() == b"next binary"
    SLEEP_FIXTURES = build_sleep_fixtures(Path(scripts))
    guarded_transaction(server, successive=True)
    guarded_transaction(server, nightly_isa="armv7")
    guarded_transaction(server, nightly_isa="mipsel")
    guarded_transaction(server, fail_health=True)
    guarded_transaction(server, fail_health=True, legacy_rollback=True)
    guarded_transaction(server, print_race=True)
    guarded_transaction(server, policy_race=2)
    guarded_transaction(server, policy_race=2, invalid_lock_race=True)
    guarded_transaction(server, policy_race=6)
    guarded_transaction(server, fail_publish=True)
    guarded_transaction(server, fail_service=True)
    guarded_transaction(server, legacy_init=True)
    guarded_transaction(server, optional_policy=True)
    guarded_transaction(server, policy_race=2, optional_policy=True)
    server.shutdown()
    thread.join()
print("ok - verified detached update, liveness rollback, lock and state races")
PY
