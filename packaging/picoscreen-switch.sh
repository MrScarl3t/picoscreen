#!/bin/sh
# Purpose: Switches OpenCentauri gui-switcher between picoscreen and the prior UI.
# Ownership: Writes the gui-switcher screen_ui setting and one previous-ui note.
# Threading: Single-shot; run while the GUI service is stopped or restarting.
# Lifetime: previous-ui persists until disable; no other state is retained.
# Related: packaging/picoscreen.initd, docs/DEPLOY.md.
#
# Usage: picoscreen-switch.sh {enable|disable|status}
#   enable   remember the current gui-switcher UI, select picoscreen, start it
#   disable  restore the remembered UI and start it again
#   status   print the selected gui-switcher UI and picoscreen service state

set -u
PREFIX=${PICOSCREEN_PREFIX:-/user-resource/picoscreen}
STATE_DIR=${PICOSCREEN_STATE_DIR:-/etc/picoscreen}
PREV_FILE=$STATE_DIR/previous-ui
INITD=/etc/init.d/picoscreen
PICO_INITD=/etc/init.d/picoscreen
CM=${CONFIG_MANAGER:-config-manager}

current_ui() {
    _ui=$("$CM" ui screen_ui 2>/dev/null) || return 1
    printf '%s' "$_ui" | tr -d '[:space:]'
}

set_ui() {
    "$CM" ui screen_ui "$1" >/dev/null 2>&1
}

start_ui() {
    for init in "/etc/init.d/$1" "/etc/init.d/S99$1"; do
        if [ -x "$init" ]; then
            "$init" start
            return $?
        fi
    done
    echo "picoscreen-switch: no init script for $1" >&2
    return 1
}

enable() {
    previous=
    if [ ! -f "$PREV_FILE" ]; then
        previous=$(current_ui) || return 1
    fi
    mkdir -p "$STATE_DIR" || return 1
    set_ui picoscreen || return 1
    if [ ! -f "$PREV_FILE" ]; then
        printf '%s\n' "$previous" >"$PREV_FILE" || return 1
    fi
    "$INITD" restart
}

disable() {
    ui=grumpyscreen
    if [ -f "$PREV_FILE" ]; then
        ui=$(cat "$PREV_FILE") || return 1
        [ -n "$ui" ] || ui=grumpyscreen
    fi
    set_ui "$ui" || return 1
    PICOSCREEN_RESTORE_GUI=0 "$INITD" stop || return 1
    start_ui "$ui" || return 1
    rm -f "$PREV_FILE" || return 1
}

case "${1:-}" in
enable)
    enable
    ;;
disable)
    disable
    ;;
status)
    current=$(current_ui) || exit 1
    printf 'gui-switcher ui: %s\n' "$current"
    [ ! -f "$PREV_FILE" ] || printf 'previous ui: %s\n' "$(cat "$PREV_FILE")"
    if [ -x "$PICO_INITD" ]; then
        "$PICO_INITD" status
    else
        echo "picoscreen init script is not installed"
    fi
    ;;
*)
    echo "Usage: $0 {enable|disable|status}" >&2
    exit 1
    ;;
esac

exit $?
