---
globs:
  - "**/moonraker/**"
  - "**/api/**"
  - "**/printer/**"
  - "**/storage/**"
keywords:
  - moonraker
  - websocket
  - backend
  - api
  - reconnect
  - subscription
  - klipper
  - async
---

# Backend rules (Moonraker / async)

Status: backend crates not yet in repo. Verify crate layout and Moonraker API version before assuming paths.

## Architecture
- Transport (HTTP/WebSocket) isolated from domain logic. Domain code takes a trait, not a concrete client.
- Printer state is a single owner task. UI reads snapshots or channels, never shares mutable state.
- Commands go through adapters. Capability detection (Klipper vs Kalico) happens once at connect.

## Async and reconnect
- Use timeouts on every network call.
- Reconnect with bounded exponential backoff. Re-subscribe after reconnect; never assume subscriptions survive.
- Cancel tasks on shutdown. No detached tasks without a handle.

## Errors
- Typed errors per layer (`thiserror` or equivalent). No `unwrap()`/`expect()` outside tests.
- Surface printer-unreachable as UI state, not a crash.

## Offline-first testing
- All tests run against mocks or recorded fixtures. No live printer required.
- Mock Moonraker responses in `tests/fixtures/`. Keep fixtures small and redacted.
- Never hard-code `192.168.178.141` in source or tests. Use a configurable test address or a loopback mock.
- Test command (WSL): see `wsl-build.md`.
