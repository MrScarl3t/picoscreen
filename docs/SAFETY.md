# PicoScreen Safety

PicoScreen is a touchscreen user interface for monitoring and commanding a
Klipper/Moonraker 3D printer. It is a convenience and control UI, not a
certified safety device.

## Intended Use

PicoScreen displays printer status and submits operator-requested commands
(heaters, motion, homing, print jobs, and emergency stop) to a locally
configured Moonraker instance. It must be used only with printer hardware that
has its own independent safety design, firmware protections, and physical
controls.

## On-Screen E-STOP

The on-screen E-STOP button sends the software emergency-stop command `M112`
through Moonraker. It is only a software command:

- It is **not** a hardware emergency stop and does not satisfy ISO 13850 or
  equivalent safety-control requirements.
- It depends on the display being powered, the OS and PicoScreen running, the
  local network and Moonraker being reachable, and Klipper processing the
  command. Any of these can fail.
- When the Moonraker connection is offline, PicoScreen does not send the
  command and shows an on-screen warning. Use the printer's physical power
  switch in that situation.
- It does not replace a physical emergency stop, main power disconnect, thermal
  fuses, or the printer manufacturer's safety instructions.

## OEM and Integrator Responsibilities

Anyone who embeds or distributes PicoScreen in a printer or other product takes
on the legal obligations of the manufacturer for that product. This includes,
as applicable, risk assessment, hardware safety design, verification and
validation, CE marking, technical documentation, vulnerability handling, and
security updates.

Without limiting the above, OEM integrators are responsible for compliance
with, among other applicable rules:

- **EU Machinery Regulation (EU) 2023/1230** (and its transition from the
  Machinery Directive);
- **EU Product Liability Directive (EU) 2024/2853** and its national
  implementations;
- **EU Cyber Resilience Act (Regulation (EU) 2024/2847)** for products with
  digital elements placed on the EU market.

PicoScreen is not a complete machine, a safety-related control system, or a
certified medical, automotive, or industrial safety component. Do not rely on
PicoScreen for thermal-runaway protection or emergency stopping. Always keep a
physical emergency stop and main power switch accessible and test them
regularly.

## Warranty and Liability

PicoScreen is provided under the PicoScreen Source-Available License on an
"as is" basis, without warranties or guarantees of fitness for a particular
purpose or safe operation. See [LICENSE](../LICENSE) for the full terms.
