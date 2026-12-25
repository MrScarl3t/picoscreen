#!/bin/sh
# Purpose: Switch the Centauri Carbon 2 touch UI between PicoScreen and GrumpyScreen.
# Ownership: Runs local `ssh` only; the printer copy is streamed over stdin, nothing is written.
# Threading: Single-shot CLI; no background processes.
# Lifetime: Reads its own file for the remote run; uses pidfiles and init scripts on the printer.
# Related: scripts/switch-printer-ui.ps1, scripts/switch-printer-ui.bat, packaging/picoscreen-switch.sh.
#
# Usage: switch-printer-ui.sh [pico|grumpy|status] [--host HOST] [--user USER] [--local]
#
#   pico    stop GrumpyScreen, set gui-switcher to picoscreen, start PicoScreen, wake the panel
#   grumpy  stop PicoScreen, restore gui-switcher to grumpyscreen, start GrumpyScreen
#   status  show both UIs, the selected gui-switcher entry, backlight and framebuffer blank state
#
# Without --local the script streams itself to the printer over SSH:
#   PS_SWITCH_REMOTE=1 sh -s -- <action>
set -u

HOST=${PS_PRINTER_HOST:-}
PRINTER_USER=${PS_PRINTER_USER:-root}
PREFIX=${PICOSCREEN_PREFIX:-/user-resource/picoscreen}
ACTION=status
LOCAL=0
SSH_OPTS="-o BatchMode=yes -o ConnectTimeout=8"

PICO_INIT=${PICO_INIT:-/etc/init.d/picoscreen}
GRUMPY_INIT=${GRUMPY_INIT:-/etc/init.d/grumpyscreen}
PICO_PID=${PICO_PID:-/var/run/picoscreen.pid}
GRUMPY_PID=${GRUMPY_PID:-/var/run/gui.pid}
BACKLIGHT=${BACKLIGHT:-/sys/class/backlight/backlight/brightness}
FB_BLANK=${FB_BLANK:-/sys/class/graphics/fb0/blank}

usage() {
    cat <<'EOF'
usage: switch-printer-ui.sh [pico|grumpy|status] [--host HOST] [--user USER] [--local]

  pico    stop GrumpyScreen, select picoscreen in gui-switcher, start PicoScreen, wake the panel
  grumpy  stop PicoScreen, restore grumpyscreen in gui-switcher, start GrumpyScreen
  status  show both UIs, the gui-switcher selection, backlight and blank state

Set PS_PRINTER_HOST or pass --host HOST for SSH; --local runs on the printer itself.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
    pico | grumpy | status) ACTION=$1 ;;
    --host)
        shift
        HOST=${1:-$HOST}
        ;;
    --user)
        shift
        PRINTER_USER=${1:-$PRINTER_USER}
        ;;
    --local) LOCAL=1 ;;
    -h | --help)
        usage
        exit 0
        ;;
    *)
        echo "switch-printer-ui: unknown argument: $1" >&2
        usage >&2
        exit 2
        ;;
    esac
    shift
done

if [ "$LOCAL" -eq 0 ] && [ -z "$HOST" ]; then
    echo "switch-printer-ui: set PS_PRINTER_HOST or pass --host HOST" >&2
    usage >&2
    exit 2
fi

pid_running() {
    [ -f "$1" ] || return 1
    pid=$(cat "$1" 2>/dev/null) || return 1
    [ -n "$pid" ] || return 1
    kill -0 "$pid" 2>/dev/null
}

pid_text() {
    if pid_running "$1"; then
        echo "running (pid $(cat "$1"))"
    else
        echo "stopped"
    fi
}

set_screen_ui() {
    command -v config-manager >/dev/null 2>&1 || return 0
    config-manager ui screen_ui "$1" >/dev/null 2>&1 || true
    if [ "$(config-manager ui screen_ui 2>/dev/null)" != "$1" ]; then
        echo "note: gui-switcher keeps '$(config-manager ui screen_ui 2>/dev/null)'; picoscreen starts from its own init script" >&2
    fi
}

# The vendor `brightness` helper clamps 1..20 up to 20, so write sysfs directly.
wake_display() {
    level=
    cfg=$PREFIX/etc/picoscreen/picoscreen.cfg
    if [ -f "$cfg" ]; then
        level=$(sed -n 's/^[[:space:]]*backlight:[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$cfg" | tail -n 1)
    fi
    [ -n "$level" ] || level=100
    if [ -w "$BACKLIGHT" ]; then
        printf '%s\n' "$level" >"$BACKLIGHT" 2>/dev/null || true
    fi
    if [ -w "$FB_BLANK" ]; then
        printf '0\n' >"$FB_BLANK" 2>/dev/null || true
    fi
    echo "display: backlight=$level fb0_blank=0"
}

require_init() {
    if [ ! -x "$1" ]; then
        echo "switch-printer-ui: target init script is not executable: $1" >&2
        return 1
    fi
}

restore_ui() {
    if "$1" start >/dev/null 2>&1; then
        echo "switch-printer-ui: restored $2" >&2
        return 0
    fi
    echo "switch-printer-ui: failed to restore $2" >&2
    return 1
}

do_pico() {
    require_init "$PICO_INIT" || return 1
    stopped_grumpy=0
    if [ -x "$GRUMPY_INIT" ]; then
        if ! "$GRUMPY_INIT" stop >/dev/null 2>&1; then
            echo "switch-printer-ui: failed to stop grumpyscreen" >&2
            return 1
        fi
        stopped_grumpy=1
    fi
    if ! "$PICO_INIT" start; then
        echo "switch-printer-ui: failed to start picoscreen" >&2
        if [ "$stopped_grumpy" -eq 1 ]; then
            restore_ui "$GRUMPY_INIT" grumpyscreen || true
        fi
        return 1
    fi
    set_screen_ui picoscreen
    wake_display
    echo "picoscreen: $(pid_text "$PICO_PID")"
}

do_grumpy() {
    require_init "$GRUMPY_INIT" || return 1
    stopped_pico=0
    if [ -x "$PICO_INIT" ]; then
        if ! "$PICO_INIT" stop >/dev/null 2>&1; then
            echo "switch-printer-ui: failed to stop picoscreen" >&2
            return 1
        fi
        stopped_pico=1
    fi
    if ! "$GRUMPY_INIT" start; then
        echo "switch-printer-ui: failed to start grumpyscreen" >&2
        if [ "$stopped_pico" -eq 1 ]; then
            restore_ui "$PICO_INIT" picoscreen || true
        fi
        return 1
    fi
    set_screen_ui grumpyscreen
    echo "grumpyscreen: $(pid_text "$GRUMPY_PID")"
}

do_status() {
    echo "picoscreen:   $(pid_text "$PICO_PID")"
    echo "grumpyscreen: $(pid_text "$GRUMPY_PID")"
    backlight=$(cat "$BACKLIGHT" 2>/dev/null) || backlight=?
    blank=$(cat "$FB_BLANK" 2>/dev/null) || blank=?
    echo "display: backlight=$backlight fb0_blank=$blank"
    if command -v config-manager >/dev/null 2>&1; then
        echo "gui-switcher: ui=$(config-manager ui screen_ui 2>/dev/null) brightness=$(config-manager ui screen_brightness 2>/dev/null)"
    fi
}

if [ "${PS_SWITCH_REMOTE:-0}" = "1" ] || [ "$LOCAL" = "1" ]; then
    case "$ACTION" in
    pico) do_pico ;;
    grumpy) do_grumpy ;;
    status) do_status ;;
    esac
    exit $?
fi

if ! command -v ssh >/dev/null 2>&1; then
    echo "switch-printer-ui: ssh not found" >&2
    exit 1
fi

# shellcheck disable=SC2086
exec ssh $SSH_OPTS "$PRINTER_USER@$HOST" "PS_SWITCH_REMOTE=1 sh -s -- $ACTION" <"$0"
