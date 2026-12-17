# Privacy

PicoScreen is designed to work fully locally. It collects no personal data and
makes no outbound connections other than to the Moonraker instance you
configure.

## Zero Telemetry

- No telemetry
- No analytics
- No crash reporting or usage tracking
- No advertising identifiers or accounts
- No cloud services, cloud sync, or remote updates initiated by PicoScreen

## Local Data Only

PicoScreen may read and write configuration and operational data on the local
device, such as display and theme settings, layout preferences, hardware
profile settings, and optional local logs. This data stays on the device unless
the operator chooses to export or share it.

Moonraker and printer data (printer name, status, files, and job information)
is displayed from the Moonraker endpoint configured by the operator on the
local network.

## Credentials

If a Moonraker API token is supplied through the
`PICOSCREEN_MOONRAKER_TOKEN` environment variable, it is held in process memory
only for authenticating local requests. Tokens and Wi-Fi passphrases are never
written to PicoScreen logs, diagnostics, or settings-export files, and are not
sent to any third party.

## GDPR / AVG

PicoScreen does not collect or process personal data on behalf of the project,
so there is no project-side personal data to access, correct, or erase under
the EU General Data Protection Regulation (GDPR) or the Dutch AVG. Device
owners and OEMs remain responsible for any data stored in their local
configuration, Moonraker installation, or network infrastructure.

Privacy questions can be raised through the project's GitHub issue tracker
without including personal or credential data.
