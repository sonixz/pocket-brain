# CrossPoint integration plan and license consequences

> Loop 002 · Source read: CrossPoint Reader `develop` at commit `ebccd997` (2026-12-15), read-only clone outside the repository · Last reviewed: 2026-12-15
> This is an engineering reading of licenses, **not legal advice**. Nothing was installed on the device.

## 1. The owner's direction

"conserver/réutiliser CrossPoint autant que possible" (owner, 2026-12-15). This supersedes the Loop 001 leaning of D-004 (start clean on the FreeInk SDK). See D-008 in [DECISIONS.md](../DECISIONS.md).

## 2. What CrossPoint already gives us on the X4 Pro

| Need | CrossPoint today | Status |
|---|---|---|
| Board support | `[env:x4pro]`: `esp32-s3-devkitc1-n16r8`, `dio_opi` PSRAM, SDMMC 1-bit card through SdFat's block-device API, TinyUSB CDC/MSC | Established (platformio.ini) |
| Display, buttons, fonts, UI | FreeInk SDK submodule (MIT) | Established |
| Wi-Fi setup and storage of credentials | Yes (settings activities) | Established |
| HTTP server | Arduino `WebServer` (file manager, settings) | Established |
| mDNS | `MDNS.begin(hostname)`, `crosspoint.local` | Established |
| Flash layout | 16 MB, two 6.25 MB OTA slots, 3.4 MB SPIFFS, coredump | Established; Pocket Brain now uses the same map ([partitions/x4pro-16MB.csv](../partitions/x4pro-16MB.csv)) |
| Plugins on the SD card | Data, JavaScript and `device.json` only; no native code | Established. An MCP server therefore **needs a firmware fork**, not a plugin |
| Web server authentication | **None** | Established, a risk ([security-tls-secrets.md](security-tls-secrets.md)) |

## 3. Integration design (proposed)

```mermaid
---
title: Pocket Brain inside a CrossPoint fork (scope: proposed Loop 003 firmware) · Last reviewed: 2026-12-15
---
flowchart LR
  subgraph fork[CrossPoint fork, GPLv3 binary]
    ui[CrossPoint UI and reader]
    act[Pocket Brain activity: server screen, pairing QR, approve or deny]
    web[Arduino WebServer, existing]
    mdns[ESPmDNS, existing]
    subgraph pblibs[Pocket Brain libraries, MIT source]
      core[pb_core]
      mcp[pb_mcp]
    end
  end
  sd[(microSD: PARA notes)]
  agent([Coding agent on the LAN])
  ui --> act
  act --> mcp
  web -- /mcp and /pair routes --> mcp
  mcp --> core
  core --> sd
  mdns -. _pocketbrain._tcp .-> agent
  agent -- MCP over HTTP with bearer token --> web
```

The diagram shows the smallest change to CrossPoint that gives the owner an MCP server: one new activity (a screen) and a few routes on the web server it already runs. The Pocket Brain code stays in its own libraries, copied in as a git submodule or a PlatformIO library, so it keeps its MIT license and its host tests. It leaves out the reader features, which stay untouched, and the tunnel client, which comes later.

Steps for Loop 003 (proposed, nothing done yet):
1. Fork `crosspoint-reader/crosspoint-reader` on GitHub as a separate repository; keep `develop` tracked upstream.
2. Add `pb_core` and `pb_mcp` as a library dependency, pinned by commit.
3. Add a "Pocket Brain" activity: starts the service, shows the pairing QR code and the approve/deny prompt, lists and revokes tokens.
4. Route `/mcp`, `/pair`, `/.well-known/pocket-brain` from CrossPoint's web server to `HttpService`; add the `_pocketbrain._tcp` mDNS service.
5. Protect CrossPoint's own unauthenticated routes while the MCP server is on (token check or off).
6. Build in CI and measure flash and heap. **No upload** without a new explicit authorisation and a tested restore.

## 4. License consequences

| Fact | Status |
|---|---|
| CrossPoint original code is MIT | Established (`LICENSE`) |
| The combined CrossPoint firmware binary is **GPLv3**, because it links wolfSSL | Established (`LICENSE`, `licenses/README.md`) |
| wolfSSL is used by HTTP downloads, OTA updates, OPDS, KOReader sync, LCP content protection and a secure networking layer | Established (code read) |
| Pocket Brain's `pb_core` and `pb_mcp` are MIT and contain no CrossPoint or wolfSSL code | Established |
| Linking MIT code into a GPLv3 binary is allowed; the MIT files stay MIT as source | Established (MIT is GPL-compatible) |

Consequences (proposed, owner to confirm in D-009):
1. **The fork's firmware binary is distributed under GPLv3.** Every binary release must come with the complete corresponding source, including submodules and the exact library versions (a GitHub source archive leaves submodules out).
2. **The Pocket Brain repository stays MIT.** Only the fork repository carries the GPLv3 obligations for the combined work.
3. **Removing wolfSSL later** (replacing it with mbedTLS, Apache-2.0, which ships with ESP-IDF) would make a permissive binary possible again. That is a large change in CrossPoint (OTA, OPDS, LCP) and is not planned.
4. LGPL-2.1 parts (Arduino-ESP32, arduinoWebSockets) remain: GPLv3 distribution with full source satisfies them.
5. The Loop 001 release checklist in [third-party-licenses.md](third-party-licenses.md) applies to the fork.

## 5. Device safety

Installing CrossPoint or the fork on the X4 Pro is a **flash write**. It needs:
- a second independent backup read with a matching SHA-256 (only one read exists, made with the CrossPoint web debug tool),
- a documented and tested restore path,
- a new explicit authorisation from the owner for that exact action.

None of this is done in Loop 002.
