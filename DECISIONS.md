# Decisions · Pocket Brain

Status values: **confirmed** (by the owner), **proposed** (agent recommendation), **assumed** (default taken while the owner was away), **superseded**.

## D-001 · Public repository on GitHub — confirmed (2026-12-15)
- **Context:** open-source project run with Loop0.
- **Decision:** public repository `sonixz/pocket-brain`. "propriétaire confirme dépôt GitHub public pocket-brain" (owner, 2026-12-15).
- **Consequences:** strict `.gitignore`, a public-safety scan and redacted hardware documents. Private material lives in the owner's Second Brain or local backups.

## D-002 · MIT for original code — proposed (2026-12-15)
- **Context:** "MIT proposé pour code original; audit dépendances et notices obligatoire avant release" (owner's note, 2026-12-15).
- **Alternatives:** Apache-2.0 (patent grant, longer notices); GPLv3 (aligned with CrossPoint's combined binary).
- **Consequences:** the source stays MIT. A binary that links wolfSSL would be GPLv3 as a whole.

## D-003 · Stack: C++17 core tested on the host + PlatformIO/Arduino-ESP32 firmware — proposed (2026-12-15)
- **Context:** the owner asked for "Architecture C++/PlatformIO proposée". CrossPoint uses the same platform (pioarduino 55.03.311, Arduino framework).
- **Alternatives:** ESP-IDF directly (more control, less reuse); Rust on ESP32-C3 (safer memory, little e-ink ecosystem).
- **Why:** reuse of the e-ink drivers and the community stack. The core has no Arduino dependency, so it runs host tests in milliseconds.

## D-004 · No CrossPoint fork in Loop 001; reuse decision in Loop 002 — superseded by D-008 (2026-12-15)
- **Context:** CrossPoint and the FreeInk SDK are MIT, but CrossPoint's combined binary is GPLv3 (wolfSSL).
- **Options for Loop 002:** (a) fork CrossPoint and add a Notes mode; (b) start clean and depend on the FreeInk SDK for display and input; (c) contribute upstream.
- **Leaning:** (b), keeping the firmware permissive and free of wolfSSL. To be decided on evidence: RAM headroom, driver coverage of the confirmed model.

## D-005 · Target chip ESP32-C3 (Xteink X4/X3) — superseded by D-010 (2026-12-15)
- **Evidence:** Espressif USB-Serial/JTAG (303A:1001) seen on Windows. CrossPoint lists X4/X3 as ESP32-C3.
- **Revisit:** when the owner confirms the model, or after an authorised `get_security_info`.

## D-006 · Host checks via Makefile, not CMake — proposed
- **Why:** g++ and make are present everywhere. CMake is not installed. The core is small.
- **Revisit:** if the core grows beyond a handful of files or needs a Windows-native build.

## D-007 · Never burn eFuses, never enable secure boot or flash encryption from this project — proposed
- **Why:** these changes cannot be undone, and they can make the device impossible to reflash or restore. This is consistent with the owner's ban on "eFuse" actions without authorisation.

## D-008 · Reuse CrossPoint: fork it and add a Pocket Brain activity — confirmed direction, plan proposed (2026-12-15)
- **Context:** "conserver/réutiliser CrossPoint autant que possible" (owner, 2026-12-15). SD plugins cannot run native code, so an MCP server needs firmware changes.
- **Decision:** a separate fork of CrossPoint adds one activity and a few web routes; Pocket Brain code lives in its own MIT libraries (`pb_core`, `pb_mcp`), linked into the fork. Plan in [docs/crosspoint-integration.md](docs/crosspoint-integration.md).
- **Alternatives:** clean firmware on the FreeInk SDK (the Loop 001 leaning; more work, permissive binary); upstream contribution (depends on CrossPoint maintainers).
- **Consequences:** see D-009. Nothing is installed on the device without a new authorisation.

## D-009 · The fork's binary is GPLv3; Pocket Brain sources stay MIT — proposed (2026-12-15)
- **Context:** CrossPoint's combined binary is GPLv3 because it links wolfSSL.
- **Decision:** accept GPLv3 for the fork's firmware binary (full corresponding source with every release); keep this repository MIT.
- **Alternatives:** replace wolfSSL with mbedTLS in the fork (large change); stay off CrossPoint (contradicts D-008).
- **To confirm by the owner** together with D-002 (MIT).

## D-010 · Target: Xteink X4 Pro, ESP32-S3, 16 MB flash, 8 MB PSRAM — confirmed (2026-12-15)
- **Evidence:** owner confirmation of the model, and one authorised read-only `get_security_info` (redacted summary in [docs/hardware-audit.md](docs/hardware-audit.md)).
- **Consequences:** default PlatformIO env `x4pro`, same board profile and partition map as CrossPoint's `[env:x4pro]`. The ESP32-C3 env stays only as a portability check.

## D-011 · Serve MCP 2026-07-28 (stateless) and 2025-11-25 (legacy) on one endpoint — proposed (2026-12-15)
- **Context:** the latest MCP revision (2026-07-28) removes `initialize` and `ping` and adds `server/discover` and mandatory headers. Most coding agents still speak 2025-11-25 or 2025-06-18. The owner asked for "tools/list + ping authentifiés".
- **Decision:** a request whose `params._meta` carries `io.modelcontextprotocol/protocolVersion` is served statelessly with the header checks; otherwise legacy semantics apply (`initialize`, `ping`). No session ids are issued.
- **Why:** works with today's agents and with the newest spec; `ping` exists only in the legacy revision.

## D-012 · Per-agent static bearer tokens with device-confirmed pairing, not OAuth — proposed (2026-12-15)
- **Context:** MCP authorization is optional; when used it is OAuth 2.1. An e-reader cannot run an authorization server with a browser login.
- **Decision:** one random token per agent (`pbt_…`, 256 bits), read or read+write, stored as SHA-256 only, revocable on the device; obtained by a 2-minute pairing code shown as a QR code and approved on the device.
- **Alternatives:** OAuth 2.1 with a host-side authorization server (heavier, needs a computer); a single shared password (no revocation per agent).
- **Revisit:** if MCP clients require OAuth for remote servers, or for the tunnel path.

## D-013 · Plain HTTP on the LAN for V1, TLS with a pinned certificate next — proposed (2026-12-15)
- **Risk accepted for V1:** tokens and notes travel in clear on the home Wi-Fi. Mitigations: per-agent revocable tokens, read-only default, server on only while its screen is open, Origin check.
- **Next:** TLS on the device with mbedTLS and a certificate fingerprint in the pairing QR code, measured on the hardware. Details in [docs/security-tls-secrets.md](docs/security-tls-secrets.md).

## D-014 · Secure MCP Tunnel: official client on the computer first, native C++ client later — proposed (2026-12-15)
- **Evidence:** the wire protocol is public and documented for any language; OpenAI does not say whether embedded third-party clients are supported. A message-layer prototype is built and unit-tested; nothing was sent to OpenAI ([docs/secure-mcp-tunnel-study.md](docs/secure-mcp-tunnel-study.md)).
- **Decision:** validate the chain with `openai/tunnel-client` on the computer forwarding to the device's LAN endpoint; port to the device after the owner provides a test tunnel and a restricted key.
