@echo off
rem Purpose: Switch the Centauri Carbon 2 touch UI from CMD.
rem Keep the remote commands in sync with scripts/switch-printer-ui.sh.
rem Usage: switch-printer-ui.bat [pico^|grumpy^|status]
setlocal

set "ACTION=%~1"
if "%ACTION%"=="" set "ACTION=status"

set "PRINTER_HOST=%PS_PRINTER_HOST%"
if "%PRINTER_HOST%"=="" (
  echo Set PS_PRINTER_HOST before running this script.
  exit /b 2
)
set "PRINTER_USER=%PS_PRINTER_USER%"
if "%PRINTER_USER%"=="" set "PRINTER_USER=root"

set "SSH_OPTS=-o BatchMode=yes -o ConnectTimeout=8"
set "TARGET=%PRINTER_USER%@%PRINTER_HOST%"

if /i "%ACTION%"=="pico" goto pico
if /i "%ACTION%"=="grumpy" goto grumpy
if /i "%ACTION%"=="status" goto status
echo Usage: %~nx0 [pico^|grumpy^|status]
exit /b 2

:pico
ssh %SSH_OPTS% %TARGET% "[ -x /etc/init.d/picoscreen ] || { echo picoscreen init script not executable >&2; exit 1; }; if [ -x /etc/init.d/grumpyscreen ]; then /etc/init.d/grumpyscreen stop >/dev/null 2>&1 || { echo failed to stop grumpyscreen >&2; exit 1; }; fi; if ! /etc/init.d/picoscreen start; then if [ -x /etc/init.d/grumpyscreen ]; then /etc/init.d/grumpyscreen start >/dev/null 2>&1 || echo failed to restore grumpyscreen >&2; fi; exit 1; fi; if command -v config-manager >/dev/null 2>&1; then config-manager ui screen_ui picoscreen >/dev/null 2>&1 || true; fi; if command -v brightness >/dev/null 2>&1; then brightness 100 >/dev/null 2>&1 || true; fi; if [ -w /sys/class/graphics/fb0/blank ]; then echo 0 > /sys/class/graphics/fb0/blank; fi && echo picoscreen started"
exit /b %ERRORLEVEL%

:grumpy
ssh %SSH_OPTS% %TARGET% "[ -x /etc/init.d/grumpyscreen ] || { echo grumpyscreen init script not executable >&2; exit 1; }; if [ -x /etc/init.d/picoscreen ]; then /etc/init.d/picoscreen stop >/dev/null 2>&1 || { echo failed to stop picoscreen >&2; exit 1; }; fi; if ! /etc/init.d/grumpyscreen start; then if [ -x /etc/init.d/picoscreen ]; then /etc/init.d/picoscreen start >/dev/null 2>&1 || echo failed to restore picoscreen >&2; fi; exit 1; fi; if command -v config-manager >/dev/null 2>&1; then config-manager ui screen_ui grumpyscreen >/dev/null 2>&1 || true; fi && echo grumpyscreen started"
exit /b %ERRORLEVEL%

:status
ssh %SSH_OPTS% %TARGET% "S() { if [ -f $1 ] && kill -0 $(cat $1 2>/dev/null) 2>/dev/null; then echo $2 running pid $(cat $1); else echo $2 stopped; fi; }; S /var/run/picoscreen.pid picoscreen; S /var/run/gui.pid grumpyscreen; echo display: backlight=$(cat /sys/class/backlight/backlight/brightness 2>/dev/null) fb0_blank=$(cat /sys/class/graphics/fb0/blank 2>/dev/null); if command -v config-manager >/dev/null 2>&1; then echo gui-switcher: ui=$(config-manager ui screen_ui 2>/dev/null) brightness=$(config-manager ui screen_brightness 2>/dev/null); fi"
exit /b %ERRORLEVEL%
