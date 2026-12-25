<#
.SYNOPSIS
    Switches the Centauri Carbon 2 touch UI between PicoScreen and GrumpyScreen.

.DESCRIPTION
    Thin Windows wrapper around the printer init scripts; keep the remote
    commands in sync with scripts/switch-printer-ui.sh.

    pico    stop GrumpyScreen, select picoscreen in gui-switcher, start PicoScreen, wake the panel
    grumpy  stop PicoScreen, restore grumpyscreen in gui-switcher, start GrumpyScreen
    status  show both UIs, the gui-switcher selection, backlight and blank state

.EXAMPLE
    .\scripts\switch-printer-ui.ps1 pico
    .\scripts\switch-printer-ui.ps1 status
#>
[CmdletBinding()]
param(
    [ValidateSet('pico', 'grumpy', 'status')]
    [string]$Action = 'status',

    [string]$PrinterHost = $env:PS_PRINTER_HOST,

    [string]$PrinterUser = $env:PS_PRINTER_USER
)

$ErrorActionPreference = 'Stop'

if (-not $PrinterHost) { throw 'Set PS_PRINTER_HOST or pass -PrinterHost.' }
if (-not $PrinterUser) { $PrinterUser = 'root' }

$statusCommand = 'S() { if [ -f "$1" ] && kill -0 "$(cat "$1" 2>/dev/null)" 2>/dev/null; then echo "$2 running (pid $(cat "$1"))"; else echo "$2 stopped"; fi; }; S /var/run/picoscreen.pid picoscreen; S /var/run/gui.pid grumpyscreen; echo "display: backlight=$(cat /sys/class/backlight/backlight/brightness 2>/dev/null) fb0_blank=$(cat /sys/class/graphics/fb0/blank 2>/dev/null)"; command -v config-manager >/dev/null 2>&1 && echo "gui-switcher: ui=$(config-manager ui screen_ui 2>/dev/null) brightness=$(config-manager ui screen_brightness 2>/dev/null)"; exit 0'

$picoCommand = '[ -x /etc/init.d/picoscreen ] || { echo picoscreen init script not executable >&2; exit 1; }; if [ -x /etc/init.d/grumpyscreen ]; then /etc/init.d/grumpyscreen stop >/dev/null 2>&1 || { echo failed to stop grumpyscreen >&2; exit 1; }; fi; if ! /etc/init.d/picoscreen start; then if [ -x /etc/init.d/grumpyscreen ]; then /etc/init.d/grumpyscreen start >/dev/null 2>&1 || echo failed to restore grumpyscreen >&2; fi; exit 1; fi; if command -v config-manager >/dev/null 2>&1; then config-manager ui screen_ui picoscreen >/dev/null 2>&1 || true; fi; if command -v brightness >/dev/null 2>&1; then brightness 100 >/dev/null 2>&1 || true; fi; if [ -w /sys/class/graphics/fb0/blank ]; then echo 0 > /sys/class/graphics/fb0/blank; fi && echo "picoscreen: $(cat /var/run/picoscreen.pid 2>/dev/null)"'

$grumpyCommand = '[ -x /etc/init.d/grumpyscreen ] || { echo grumpyscreen init script not executable >&2; exit 1; }; if [ -x /etc/init.d/picoscreen ]; then /etc/init.d/picoscreen stop >/dev/null 2>&1 || { echo failed to stop picoscreen >&2; exit 1; }; fi; if ! /etc/init.d/grumpyscreen start; then if [ -x /etc/init.d/picoscreen ]; then /etc/init.d/picoscreen start >/dev/null 2>&1 || echo failed to restore picoscreen >&2; fi; exit 1; fi; if command -v config-manager >/dev/null 2>&1; then config-manager ui screen_ui grumpyscreen >/dev/null 2>&1 || true; fi && echo "grumpyscreen: $(cat /var/run/gui.pid 2>/dev/null)"'

$remote = switch ($Action) {
    'pico' { $picoCommand }
    'grumpy' { $grumpyCommand }
    default { $statusCommand }
}

& ssh -o BatchMode=yes -o ConnectTimeout=8 "$PrinterUser@$PrinterHost" $remote
exit $LASTEXITCODE
