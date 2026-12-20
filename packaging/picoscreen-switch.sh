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
    "$CM" ui screen_ui 2>/dev/null | tr -d '[:space:]'
}

set_ui() {
    "$CM" ui screen_ui "$1" >/dev/null 2>&1
}

enable() {
    mkdir -p "$STATE_DIR" || return 1
    if [ ! -f "$PREV_FILE" ]; then
        current_ui >"$PREV_FILE" || return 1
    fi
    set_ui picoscreen || return 1
    "$INITD" restart
}

disable() {
    ui=grumpyscreen
    [ ! -f "$PREV_FILE" ] || ui=$(cat "$PREV_FILE")
    [ -n "$ui" ] || ui=grumpyscreen
    set_ui "$ui" || return 1
    PICOSCREEN_RESTORE_GUI=0 "$INITD" stop
    if [ -x "/etc/init.d/$ui" ]; then
        "/etc/init.d/$ui" start
    fi
    rm -f "$PREV_FILE"
}

case "${1:-}" in
enable)
    enable
    ;;
disable)
    disable
    ;;
status)
    printf 'gui-switcher ui: %s\n' "$(current_ui)"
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
