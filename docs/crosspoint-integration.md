# CrossPoint integration plan and license consequences

> Loop 002, updated in Loop 003 · Source read: CrossPoint Reader `develop` at commit `ebccd997` (2026-12-15), read-only clone outside the repository · Last reviewed: 2026-12-15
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

## 3. Integration design (built in Loop 003)

```mermaid
---
title: Pocket Brain inside CrossPoint (scope: firmware build, RC5) · Last reviewed: 2026-12-17
---
flowchart LR
  subgraph repo[This repository]
    lock[firmware/crosspoint.lock]
    patches[firmware/patches: 3 small patches]
    overlay[firmware/overlay: Pocket Brain and Pocket Habit screens, HalNoteStore]
    subgraph pblibs[lib/: MIT source]
      core[pb_core]
      mcp[pb_mcp]
      mem[pb_memory]
      tls[pb_tls]
      ui[pb_ui]
    end
  end
  upstream[(CrossPoint at the pinned commit)]
  subgraph tree[Build tree, GPLv3 binary]
    cp[CrossPoint UI, reader, Wi-Fi, OTA]
    act[Pocket Brain and Pocket Habit screens]
    libs[pb_core, pb_mcp, pb_memory, pb_tls, pb_ui]
  end
  sd[(microSD: PARA notes)]
  lock --> upstream
  upstream --> tree
  patches --> cp
  overlay --> act
  pblibs --> libs
  cp -- File Transfer menu row --> act
  act --> libs
  libs --> sd
```

*How `firmware/build.sh` assembles the firmware. It fetches CrossPoint at the pinned commit, applies three small patches, adds the overlay files and copies the MIT libraries, then compiles the x4pro image. Nothing goes to the device: the build stops at `firmware.bin`.*

**Form chosen (D-015):** a pinned upstream commit plus a patch series and an overlay, inside this repository. This replaces the Loop 002 plan of a separate GitHub fork repository. One repository, one deploy key, and every change to CrossPoint can be read as a small patch. The CI job `crosspoint` runs the same script.

| Step | State after Loop 003 |
|---|---|
| Pin CrossPoint and the FreeInk SDK by commit; refuse any other commit | Done: `crosspoint.lock`, `scripts/fetch-crosspoint.sh` |
| Patch only the network menu, its dispatch and i18n; check it | Done: 3 patches, 43 added and 3 changed lines; `scripts/check-patches.sh` |
| Pocket Brain screen: index the card, show notes, words and memory; Confirm re-indexes | Done (compiled; **not run on a device**) |
| Notes on the microSD through `HalNoteStore` (CrossPoint `HalStorage`), path guard on every path | Done (compiled; the same engine is tested on the host) |
| MCP server over HTTPS, pairing QR with pin, approve/deny, agent list and revoke, NVS persistence | Done in Loop 004 (compiled; **not run on a device**) |
| `/mcp`, `/pair`, `/.well-known` on `esp_https_server` port 8765; mDNS `_pocketbrain._tcp`; CrossPoint's unauthenticated server is never started from the Pocket Brain screen | Done in Loop 004 (compiled) |
| Build in CI, size gate below 0x640000 | Done: CI job `crosspoint`, gate in `build.sh` |
| Upload | **Never** without a tested restore and the owner's separate authorisation |

Measured cost (x4pro):
- Loop 003 (screen + memory engine): static RAM +32 bytes, flash +16 932 bytes, `firmware.bin` 5 422 880 bytes;
- Loop 004 (with the HTTPS agent server): static RAM +520 bytes, flash +214 712 bytes, `firmware.bin` 5 620 656 bytes;
- unmodified CrossPoint: `firmware.bin` 5 405 952 bytes.

## 4. License consequences

| Fact | Status |
|---|---|
| CrossPoint original code is MIT | Established (`LICENSE`) |
| The combined CrossPoint firmware binary is **GPLv3**, because it links wolfSSL | Established (`LICENSE`, `licenses/README.md`) |
| wolfSSL is used by HTTP downloads, OTA updates, OPDS, KOReader sync, LCP content protection and a secure networking layer | Established (code read) |
| Pocket Brain's `pb_core` and `pb_mcp` are MIT and contain no CrossPoint or wolfSSL code | Established |
| Linking MIT code into a GPLv3 binary is allowed; the MIT files stay MIT as source | Established (MIT is GPL-compatible) |

Consequences (proposed, owner to confirm in D-009):
1. **The firmware binary is distributed under GPLv3** ([firmware/LICENSE](../firmware/LICENSE)). Every binary release must come with the complete corresponding source, including submodules and the exact library versions (a GitHub source archive leaves submodules out).
2. **Pocket Brain's libraries stay MIT.** The `firmware/` folder (patches and overlay) is GPL-3.0-or-later, because it only exists as part of the combined work. The rest of the repository stays MIT.
3. **Removing wolfSSL later** (replacing it with mbedTLS, Apache-2.0, which ships with ESP-IDF) would make a permissive binary possible again. That is a large change in CrossPoint (OTA, OPDS, LCP) and is not planned.
4. LGPL-2.1 parts (Arduino-ESP32, arduinoWebSockets) remain: GPLv3 distribution with full source satisfies them.
5. The Loop 001 release checklist in [third-party-licenses.md](third-party-licenses.md) applies to every firmware release.
6. wolfSSL 5.7.2 file headers say "GPL version 2 … or (at your option) any later version" (read in Loop 003), so distributing the whole binary under GPLv3 is allowed.

## 5. Device safety

Installing CrossPoint or the fork on the X4 Pro is a **flash write**. It needs:
- a second independent backup read with a matching SHA-256 (only one read exists, made with the CrossPoint web debug tool),
- a documented and tested restore path,
- a new explicit authorisation from the owner for that exact action.

None of this is done in Loop 002 or Loop 003. The full facts and the install plan are in [x4pro-flash-map.md](x4pro-flash-map.md).
