# Security Policy

PicoScreen is a local printer touchscreen UI. We welcome coordinated reports
from security researchers and users.

## Supported Versions

| Version | Supported |
| --- | --- |
| Latest release on `main` (`0.0.x`) | Yes |
| Older releases and forks | No |

Security fixes are prepared for the latest release line and `main`. Users
should upgrade to a current official release before reporting an issue that may
already be fixed.

## Reporting a Vulnerability

Use GitHub Security Advisories to report vulnerabilities privately:

<https://github.com/MrScarl3t/picoscreen/security/advisories/new>

Do not open a public issue for a suspected vulnerability and do not include
secrets, printer API keys, tokens, passwords, private hostnames, or private IP
addresses in a report. Redact logs and screenshots before attaching them.

Please include:

- affected PicoScreen version, build tier, ISA, and display resolution;
- printer model and firmware/Moonraker version;
- a clear description of the issue and its security impact;
- reproduction steps or a minimal proof of concept;
- any suggested mitigation.

## Response and Coordinated Disclosure

- We acknowledge reports within **24 hours** (one business day at the latest).
- Reports are triaged, reproduced, and assessed as soon as possible.
- Handling follows coordinated vulnerability disclosure principles aligned with
  the EU Cyber Resilience Act (Regulation (EU) 2024/2847): reporters are kept
  informed, a fix and advisory are coordinated with the reporter, and public
  disclosure is agreed before release where practicable.
- We aim to resolve confirmed issues within 90 days of the initial report,
  faster for issues with high impact or active exploitation, and will agree
  disclosure timing with the reporter.

## Scope

This policy covers the PicoScreen source tree, official release bundles,
installer/switch scripts, and build/release tooling. Third-party components
bundled with PicoScreen (for example LVGL, yyjson, and musl) should be reported
to their upstream projects as well; we will coordinate fixes and release
updates for components we ship.

Only test devices and printers you own or have explicit permission to test.
PicoScreen has no cloud service or hosted backend; reports should focus on the
local application, its local network interaction with Moonraker, and its
packaging.
