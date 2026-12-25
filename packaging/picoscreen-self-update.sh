#!/bin/sh
# Purpose: Apply a confirmed release through the guarded installer and PicoScreen init service.
# Ownership: Keeps update result and transient state under the installed prefix.
# Threading: One detached helper per prefix. Installer serializes activation and rollback.
# Lifetime: Confirmation expires against the host monotonic clock.
# Related: get-picoscreen.sh, src/app/ps_app_self_update.h.
set -eu

if [ "${1:-}" = --help ] && [ "$#" -eq 1 ]; then
    printf '%s\n' 'Usage: picoscreen-self-update.sh --preflight PREFIX POLICY PORT CONFIRMED_MS CHANNEL ISA TIER VERSION COMMIT TAR_SHA256' \
        '       picoscreen-self-update.sh --verify PREFIX POLICY PORT CONFIRMED_MS CHANNEL ISA TIER VERSION COMMIT TAR_SHA256 MANIFEST_URL|-' \
        '       picoscreen-self-update.sh --launch PREFIX POLICY PORT CONFIRMED_MS CHANNEL ISA TIER VERSION COMMIT TAR_SHA256 MANIFEST_URL|- known|allow-unknown' \
        '       POLICY is an explicit absolute path, ?ABSOLUTE_DEFAULT, or - for the installed default.'
    exit 0
fi
case "$#:${1:-}" in
    11:--preflight | 12:--verify | 13:--launch | 13:--apply | 13:--guard-service | \
    13:--restart-updated | 13:--restart-restored) ;;
    *)
    printf '%s\n' 'picoscreen-self-update: invalid preflight arguments' >&2
    exit 1
    ;;
esac

helper_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 -I - "$helper_dir" "$@" <<'PY'
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import signal
import socket
import stat
import subprocess
import sys
import time


os.umask(0o077)
CONFIRM_TTL_MS = 60_000
QUERY_MAX_BYTES = 8192
QUERY_SOCKET_SECONDS = 5
QUERY_DEADLINE_SECONDS = 6
LAUNCH_ACK_SECONDS = 3
SAFE_STATES = ("standby", "ready", "complete", "cancelled", "canceled")
INIT = Path("/etc/init.d/picoscreen")
PIDFILE = Path("/var/run/picoscreen.pid")
GLOBAL_POLICY = Path("/etc/picoscreen/policy.cfg")
UPDATE_ERRORS = (OSError, ValueError, TypeError, KeyError, RecursionError, http.client.HTTPException)
ISA_ALIASES = {
    "armv7": "armv7", "armv7l": "armv7",
    "aarch64": "aarch64", "arm64": "aarch64",
    "mipsel": "mipsel", "mips": "mipsel",
    "x86_64": "x86_64", "amd64": "x86_64",
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_fresh(confirmed_ms):
    remaining = CONFIRM_TTL_MS - (time.monotonic_ns() // 1_000_000 - confirmed_ms)
    require(0 < remaining <= CONFIRM_TTL_MS, "update confirmation expired or invalid")
    return remaining / 1000


def absolute_path(text):
    require(0 < len(text) <= 1024 and all(ord(ch) >= 32 for ch in text)
            and Path(text).is_absolute(), "invalid local path")
    return Path(text)


def read_policy(path, required):
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    except FileNotFoundError:
        if required:
            raise
        return None
    with os.fdopen(fd, "rb") as source:
        require(stat.S_ISREG(os.fstat(source.fileno()).st_mode), "invalid OEM policy file")
        raw = source.read(4097)
    require(len(raw) <= 4096 and b"\0" not in raw, "invalid OEM policy file")
    return raw


def default_policy_path(prefix):
    return prefix / "etc/picoscreen/policy.cfg"


POLICY_FLAGS = frozenset((
    b"allow_dev_mode", b"allow_config_ui", b"allow_theme_edit", b"allow_network_edit",
    b"allow_printers_edit", b"allow_updates_ui", b"allow_wizard", b"allow_terminal",
    b"allow_calibration", b"allow_update_channel_edit",
))
POLICY_LOCK_TOKENS = frozenset()


def check_policy(prefix, selector):
    if selector == "-" or selector.startswith("?"):
        candidate = default_policy_path(prefix) if selector == "-" else absolute_path(selector[1:])
        raw = read_policy(candidate, required=False)
        if raw is None and candidate != GLOBAL_POLICY:
            raw = read_policy(GLOBAL_POLICY, required=False)
    else:
        raw = read_policy(absolute_path(selector), required=True)
    if raw is None:
        return
    in_policy = False
    saw_policy = False
    for line in re.split(b"\r\n|\r|\n", raw):
        require(len(line) <= 192, "invalid OEM policy line")
        line = line.strip()
        if not line or line.startswith((b"#", b";")):
            continue
        if line.startswith(b"["):
            section, close, rest = line[1:].partition(b"]")
            require(close and not rest.strip(), "invalid OEM policy section")
            in_policy = section.strip() == b"policy"
            saw_policy = saw_policy or in_policy
            continue
        fields = re.split(b"[:=]", line, maxsplit=1)
        require(len(fields) == 2, "invalid OEM policy setting")
        if not in_policy:
            continue
        key, value = (field.strip() for field in fields)
        if key == b"lock_settings":
            tokens = (token.strip() for token in value.split(b","))
            require(all(not token or token in POLICY_LOCK_TOKENS for token in tokens),
                    "invalid OEM policy lock setting")
            continue
        require(key in POLICY_FLAGS and value in (b"true", b"false"), "invalid OEM policy setting")
        if key == b"allow_updates_ui":
            require(value == b"true", "updates disabled by OEM policy")
    require(saw_policy, "missing OEM policy section")


def unique_fields(items):
    result = {}
    for key, value in items:
        require(key not in result, "duplicate Moonraker result field")
        result[key] = value
    return result


def query_deadline(_signum, _frame):
    raise TimeoutError("Moonraker state query timed out")


def check_print_state(port):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=QUERY_SOCKET_SECONDS)
    signal.signal(signal.SIGALRM, query_deadline)
    signal.alarm(QUERY_DEADLINE_SECONDS)
    try:
        connection.request("GET", "/printer/objects/query?webhooks=state&print_stats=state",
                           headers={"Cache-Control": "no-cache"})
        response = connection.getresponse()
        require(response.status == 200, "Moonraker state unavailable")
        data = response.read(QUERY_MAX_BYTES + 1)
        require(len(data) <= QUERY_MAX_BYTES and response.length in (None, 0),
                "oversized or incomplete Moonraker response")
    except TimeoutError as exc:
        raise TimeoutError("Moonraker state query timed out") from exc
    finally:
        connection.close()
        signal.alarm(0)
    payload = json.loads(data, object_pairs_hook=unique_fields)
    status = payload["result"]["status"]
    require(status["webhooks"]["state"] == "ready" and
            status["print_stats"]["state"] in SAFE_STATES,
            "printer busy or state unknown")


def check_update_gate(prefix, policy, port):
    check_policy(prefix, policy)
    check_print_state(int(port))
    check_policy(prefix, policy)


def preflight(args, recovery=False):
    (_, prefix, policy, port, confirmed, channel, isa, tier, version, commit, digest) = args
    prefix = absolute_path(prefix)
    require(re.fullmatch(r"[1-9][0-9]{0,4}", port) and int(port) <= 65535,
            "invalid loopback Moonraker port")
    require(re.fullmatch(r"[0-9]{1,16}", confirmed), "invalid confirmation clock")
    require(channel in ("stable", "beta", "nightly"), "invalid release channel")
    isa = ISA_ALIASES.get(isa)
    require(isa is not None, "invalid release architecture")
    require(tier in ("ultra-eco", "eco", "balanced", "pro", "full", "full-custom"),
            "invalid release tier")
    require(re.fullmatch(r"(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2}", version)
            and re.fullmatch(r"[0-9a-f]{40}", commit) and re.fullmatch(r"[0-9a-f]{64}", digest),
            "invalid confirmed release identity")
    if not recovery:
        check_fresh(int(confirmed))
        check_update_gate(prefix, policy, port)
        check_fresh(int(confirmed))
    return prefix, policy, port, confirmed, channel, isa, tier, version, commit, digest


def verify_artifact(helper_dir, request, manifest_url):
    prefix, policy, port, confirmed, channel, isa, tier, version, commit, digest = request
    installer = Path(helper_dir) / "get-picoscreen.sh"
    command = ["sh", str(installer), "--prefix", str(prefix), "--channel", channel,
               "--isa", isa, "--tier", tier, "--verify-confirmed", version, commit, digest]
    if manifest_url != "-":
        command.extend(["--manifest-url", manifest_url])
    with subprocess.Popen(command, start_new_session=True, stdin=subprocess.DEVNULL) as child:
        try:
            require(child.wait(timeout=check_fresh(int(confirmed))) == 0,
                    "confirmed artifact verification failed")
        except subprocess.TimeoutExpired:
            os.killpg(child.pid, signal.SIGKILL)
            raise TimeoutError("update confirmation expired during verification")
    check_update_gate(prefix, policy, port)
    check_fresh(int(confirmed))


def update_command(helper_dir, request, manifest_url, unknown):
    prefix, policy, port, confirmed, channel, isa, tier, version, commit, digest = request
    require(unknown in ("known", "allow-unknown"), "invalid installed identity confirmation")
    helper = prefix / "bin/picoscreen-self-update.sh"
    require(Path(helper_dir) == helper.parent and helper.is_file() and not helper.is_symlink(),
            "self-update helper is not installed")
    installer = helper.parent / "get-picoscreen.sh"
    require(installer.is_file() and not installer.is_symlink(), "channel installer is not installed")
    command = ["sh", str(installer), "--prefix", str(prefix), "--channel", channel,
               "--isa", isa, "--tier", tier, "--moonraker-port", port, "--yes",
               "--guard-update", str(helper), policy, confirmed,
               "--verify-confirmed", version, commit, digest]
    if manifest_url != "-":
        command.extend(["--manifest-url", manifest_url])
    if unknown == "allow-unknown":
        command.append("--allow-unknown-installed")
    return helper, command


def require_supported_service():
    require(INIT.is_file() and os.access(INIT, os.X_OK), "supported PicoScreen init service missing")
    pid1 = Path("/proc/1/comm").read_text().strip()
    require(pid1 != "systemd", "self-update requires a detached init service on this platform")


def clear_update_lock(lock, log_path):
    try:
        log_path.unlink(missing_ok=True)
    finally:
        lock.rmdir()


def preserve_unpublished_result(log_path, destination, error):
    try:
        with log_path.open("a", encoding="utf-8") as log:
            print("result_recording_error={}".format(error.strerror), file=log)
    except OSError:
        pass
    try:
        log_path.replace(destination)
    except OSError:
        pass


def apply_update(helper, command, args, channel=None):
    lock = helper.parent / ".picoscreen-self-update.lock"
    try:
        lock.mkdir(mode=0o700)
    except FileExistsError as exc:
        raise ValueError("another self-update is running") from exc
    log_path = lock / "result.log"
    acknowledged = False
    try:
        flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_APPEND
        log = os.fdopen(os.open(log_path, flags, 0o600), "a", encoding="utf-8")
        with log:
            if channel is not None:
                with channel:
                    channel.sendall(b"R")
                    require(channel.recv(1) == b"A", "update launcher disappeared before acknowledgement")
            acknowledged = True
            result = 1
            try:
                preflight(["--apply", *args[:-2]])
                result = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=log,
                                        stderr=subprocess.STDOUT).returncode
            except UPDATE_ERRORS as exc:
                print("picoscreen-self-update: {}".format(exc), file=log)
            print("result_exit_code={}".format(result), file=log)
        log_path.replace(helper.parent / "picoscreen-self-update.log")
    except OSError as exc:
        if not acknowledged:
            raise
        preserve_unpublished_result(log_path, helper.parent / "picoscreen-self-update.failed.log", exc)
        raise ValueError("could not record or publish update result: {}".format(exc.strerror)) from exc
    finally:
        clear_update_lock(lock, log_path)
    return result


def run_update(helper_dir, request, args, detached):
    helper, command = update_command(helper_dir, request, args[-2], args[-1])
    require_supported_service()
    if not detached:
        return apply_update(helper, command, args)
    # Fork before creating the lock. The launcher can disappear without stranding it.
    launcher, worker = socket.socketpair(type=socket.SOCK_SEQPACKET)
    with launcher, worker:
        launcher.settimeout(LAUNCH_ACK_SECONDS)
        worker.settimeout(LAUNCH_ACK_SECONDS)
        if os.fork() != 0:
            worker.close()
            message = launcher.recv(1024)
            if message.startswith(b"E"):
                raise ValueError(message[1:].decode(errors="replace"))
            require(message == b"R", "update worker did not acknowledge launch")
            launcher.sendall(b"A")
            print("update accepted; installation pending")
            return 0
        launcher.close()
        try:
            os.setsid()
            with open(os.devnull, "r+b") as null:
                for fd in (0, 1, 2):
                    os.dup2(null.fileno(), fd)
            return apply_update(helper, command, args, worker)
        except UPDATE_ERRORS as exc:
            if worker.fileno() >= 0:
                try:
                    worker.sendall(b"E" + str(exc).encode(errors="replace")[:1023])
                except OSError:
                    pass
            return 1


def live_pid():
    try:
        with PIDFILE.open("r", encoding="ascii") as source:
            text = source.read(16).strip()
    except FileNotFoundError:
        return None
    require(re.fullmatch(r"[1-9][0-9]{0,8}", text) and int(text) > 1, "invalid service PID")
    pid = int(text)
    return pid if Path("/proc", str(pid)).exists() else None


def executable_digest(pid):
    digest = hashlib.sha256()
    with Path("/proc", str(pid), "exe").open("rb") as source:
        for chunk in iter(lambda: source.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def process_identity(pid):
    path = Path("/proc", str(pid))
    # Field 2 can contain spaces and closing parentheses. Field 22 is start time.
    fields = (path / "stat").read_bytes().rsplit(b")", 1)[-1].split()
    if len(fields) < 20 or fields[0] in (b"Z", b"X"):
        return None
    executable = (path / "exe").stat()
    return pid, fields[19], executable.st_dev, executable.st_ino


def service_options(pid, prefix, port, policy):
    with Path("/proc", str(pid), "cmdline").open("rb") as source:
        raw = source.read(8193)
    require(len(raw) <= 8192 and raw.endswith(b"\0"), "invalid running service arguments")
    command, *args = os.fsdecode(raw[:-1]).split("\0")
    require(command == str(prefix / "bin/picoscreen") and len(args) in (8, 10, 12),
            "service arguments cannot be preserved")
    options = unique_fields(zip(args[::2], args[1::2]))
    required = {"--config", "--layout", "--url", "--fb"}
    require(required <= options.keys() <= required | {"--touch", "--policy"},
            "service arguments cannot be preserved")
    explicit_policy = policy if policy != "-" and not policy.startswith("?") else None
    require(options.get("--policy") == explicit_policy,
            "running service uses a different OEM policy")
    require(options["--layout"] == str(prefix / "etc/picoscreen/layout.toml"),
            "nonstandard service layout")
    require(options["--url"] in ("http://127.0.0.1:" + port, "http://localhost:" + port),
            "running service uses a different Moonraker endpoint")
    for key in ("--config", "--fb", "--touch"):
        if key in options:
            absolute_path(options[key])
    return options


def require_init_policy_support():
    try:
        probe = subprocess.run([str(INIT), "supports-policy"], stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=3,
                               env={"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"})
    except subprocess.TimeoutExpired as exc:
        raise TimeoutError("PicoScreen init policy capability check timed out") from exc
    require(probe.returncode == 0 and probe.stdout == b"PICOSCREEN_POLICY\n",
            "PicoScreen init service does not support an explicit OEM policy")


def display_ready(lock_fd, pid):
    try:
        fd = os.open("display-ready", os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK,
                     dir_fd=lock_fd)
        try:
            marker = os.fstat(fd)
            return (stat.S_ISREG(marker.st_mode) and marker.st_size <= 32
                    and os.read(fd, 33) == f"{pid}\n".encode("ascii"))
        finally:
            os.close(fd)
    except OSError:
        return False


def service_action(mode, request, old_sha, new_sha):
    prefix, policy, port, confirmed, *_ = request
    require(all(re.fullmatch(r"[0-9a-f]{64}", digest) for digest in (old_sha, new_sha)),
            "invalid service executable digest")
    require_supported_service()
    if policy.startswith("?"):
        require(absolute_path(policy[1:]) == default_policy_path(prefix),
                "configured default policy path would change after service restart")
    lock = prefix / "bin/.picoscreen-install.lock"
    require(lock.is_dir(), "update transaction lock missing")
    marker = lock / "restart-state.json"
    pid = live_pid()
    if mode == "--guard-service":
        require(pid is not None and executable_digest(pid) == old_sha,
                "running service does not match installed build")
        options = service_options(pid, prefix, port, policy)
        if marker.exists():
            saved = json.loads(marker.read_text())
            require(saved == [pid, options], "running service changed during update")
        else:
            if "--policy" in options:
                require_init_policy_support()
            with marker.open("x", encoding="ascii") as output:
                json.dump([pid, options], output)
        return
    old_pid, options = json.loads(marker.read_text())
    if mode == "--restart-updated":
        require(pid == old_pid and executable_digest(pid) == old_sha,
                "running service changed before restart")
    else:
        if pid == old_pid and executable_digest(pid) == old_sha:
            return
        if pid is not None:
            require(executable_digest(pid) in (old_sha, new_sha), "unrecognized running service")

    env = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C",
           "PICOSCREEN_PREFIX": str(prefix), "PICOSCREEN_PIDFILE": str(PIDFILE),
           "PICOSCREEN_CONFIG": options["--config"], "PICOSCREEN_FB": options["--fb"],
           "PICOSCREEN_URL": options["--url"], "PICOSCREEN_TOUCH": options.get("--touch", "")}
    if policy != "-" and not policy.startswith("?"):
        env["PICOSCREEN_POLICY"] = policy
    if mode == "--restart-restored":
        check_policy(prefix, policy)
        print("picoscreen-self-update: printer state check bypassed for restored service",
              file=sys.stderr)
        check_policy(prefix, policy)
    else:
        check_update_gate(prefix, policy, port)
    if mode == "--restart-updated":
        check_fresh(int(confirmed))
    ready = lock / "display-ready"
    ready.unlink(missing_ok=True)
    with subprocess.Popen([str(INIT), "restart"], stdin=subprocess.DEVNULL,
                          env=env, start_new_session=True) as restart:
        try:
            require(restart.wait(timeout=20) == 0, "PicoScreen service restart failed")
        except subprocess.TimeoutExpired:
            os.killpg(restart.pid, signal.SIGKILL)
            raise TimeoutError("PicoScreen service restart timed out")
    wanted = new_sha if mode == "--restart-updated" else old_sha
    end = time.monotonic() + 5
    live_since = None
    verified = {}
    previous = None
    process_live = False
    while time.monotonic() < end:
        current = live_pid()
        identity = None
        try:
            if current is not None and current != pid:
                identity = process_identity(current)
            if identity is not None and identity not in verified:
                correct_executable = executable_digest(current) == wanted
                if correct_executable:
                    service_options(current, prefix, port, policy)
                if process_identity(current) == identity:
                    verified[identity] = correct_executable
            process_live = identity is not None and verified.get(identity, False)
        except FileNotFoundError:
            process_live = False
        now = time.monotonic()
        if process_live:
            if previous != identity or live_since is None:
                live_since = now
            elif now - live_since >= 1:
                lock_fd = os.open(lock, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
                try:
                    if display_ready(lock_fd, current):
                        os.fsync(lock_fd)
                        if display_ready(lock_fd, current):
                            return
                finally:
                    os.close(lock_fd)
        else:
            live_since = None
        previous = identity
        time.sleep(0.1)
    if mode == "--restart-restored" and process_live and live_since is not None and time.monotonic() - live_since >= 1:
        raise ValueError("previous executable is live; restored display readiness could not be verified")
    raise ValueError("PicoScreen replacement process did not confirm display readiness")


try:
    mode = sys.argv[2]
    request = preflight(sys.argv[2:13], recovery=mode == "--restart-restored")
    if mode == "--verify":
        verify_artifact(sys.argv[1], request, sys.argv[13])
    elif mode in ("--launch", "--apply"):
        sys.exit(run_update(sys.argv[1], request, sys.argv[3:], detached=mode == "--launch"))
    elif mode in ("--guard-service", "--restart-updated", "--restart-restored"):
        service_action(mode, request, *sys.argv[13:])
        sys.exit(0)
except UPDATE_ERRORS as exc:
    sys.exit("picoscreen-self-update: {}".format(exc))
sys.exit("picoscreen-self-update: verified install and service transaction unavailable")
PY
