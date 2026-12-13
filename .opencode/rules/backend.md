---
globs:
  - "**/moonraker/**"
  - "**/net/**"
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
  - poll
  - nonblocking
---

# Backend rules (Moonraker / single-threaded poll loop)

Status: backend sources not yet in repo. Verify the CMake target layout and
Moonraker API version before assuming paths.

## Architecture
- Transport (HTTP/WebSocket) is isolated from domain logic behind explicit C
  interfaces and fixed-size result structures.
- One single-threaded `poll()` loop owns input, LVGL ticks/timers, and all
  non-blocking Moonraker sockets. No network worker threads or async runtime.
- UI reads immutable snapshots through bounded queues and emits typed intents;
  it never shares mutable backend state. Binding uses `lv_subject`/`lv_observer`.
- Core validates commands against capabilities, bounds, generation, and snapshot
  freshness before transport. Detect Klipper/Kalico capabilities at connect.
- Use raw non-blocking POSIX sockets with minimal HTTP/1.1 and WebSocket code.
- Stream JSON into fixed structs with `jsmn` or `yyjson` (one parser per
  artifact). No generic DOM allocation on the hot path.
- No printer-specific `#ifdef` branches. Runtime discovery selects behavior.
- Never add `libuv`, `libhv`, or `curl`. Optional mbedTLS only in `pro`/`full`.

## Network and reconnect
- Set connect/read/write and overall deadlines on every network operation.
- Bound request, response, frame, subscription, history, and queue sizes.
- Reconnect with capped exponential backoff. Re-subscribe after reconnect;
  never assume subscriptions survive.
- Handle partial reads/writes, fragmented frames, malformed input, backpressure,
  and orderly shutdown. Close every descriptor; no detached work.

## Errors
- Use explicit status/error enums per layer. No C++ exceptions or RTTI.
- Check allocation and parser results; reject oversized or malformed data.
- Surface printer-unreachable as UI state, not a crash or infinite retry loop.

## Offline-first testing
- All tests run against fixtures or POSIX loopback mocks. No live printer required.
- Mock Moonraker responses in `tests/fixtures/`. Keep fixtures small and redacted.
- Never hard-code `192.168.178.145` in source or tests. Use a configurable test address or a loopback mock.
- Test command (WSL): see `wsl-build.md`.
