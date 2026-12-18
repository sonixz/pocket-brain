# Third-party license audit

> Loop 001, updated in Loops 002 and 003 · Checked: 2026-12-15 · Last reviewed: 2026-12-15
> CrossPoint reuse and its GPLv3 consequence: [crosspoint-integration.md](crosspoint-integration.md) (D-008, D-009).
> Scope: CrossPoint Reader (studied as a possible base) and the libraries pinned in its `platformio.ini` (develop branch, version 2.1.0).
> Method: the license label on each repository page (derived by GitHub from the LICENSE file), plus CrossPoint's `LICENSE` and `licenses/README.md`. This is an engineering audit, **not legal advice**.

## 1. What Pocket Brain ships today

| Component | License | Status |
|---|---|---|
| Pocket Brain original code (`lib/pb_core`, `lib/pb_mcp`, `lib/pb_memory`, `lib/pb_tls`, `lib/pb_ui`, `lib/pb_portal` with its page, `tools/` except `tools/pbshots` and the font in `tools/pbmock/fonts/`, `site/`, `src/`, `test/`) | MIT | In repository |
| `tools/pbshots` (Loop 011): draws the Pocket Habit screens to images on a computer. It is built against CrossPoint's font layout header (LGPLv3, from EPDiy) and its font tables (Ubuntu Sans and Noto Sans, under the fonts' own licences) | GPL-3.0-or-later, the cautious label; the program is not published | Source in repository; CrossPoint's files are not |
| The test program `test_hal_note_store` (Loop 022): MIT test code and a stand-in for the card (`test/host/fake_hal`, written from the shape of CrossPoint's storage interface, none of its code), compiled together with one file of the overlay, `firmware/overlay/src/pocketbrain/HalNoteStore.cpp` | The sources keep their own labels (MIT, and GPL-3.0-or-later for the overlay file); the program as a whole is GPL-3.0-or-later and is not published | Source in repository |
| The Ubuntu typeface in `tools/pbmock/fonts/` (Loop 012): one variable font file, unmodified, as Canonical distributes it, with its licence text beside it. The simulator and the site load it so that no page asks another host for a font. The licence counts a change of format as a modified version that must be renamed, so the file is not converted | Ubuntu Font Licence 1.0 | In repository |
| Images in `docs/brand/` (Loop 012): the mark (this project's own drawing), demo screens drawn by `tools/pbshots`, and two images composed from them with text set in the Ubuntu typeface. No font file is inside the images | Same as the documentation | In repository |
| Images in `docs/img/pocket-habit-rc5/`: screens drawn by `tools/pbshots` with made-up data. They show text set in the reader's fonts; no font file is included | Same as the documentation | In repository |
| mbedTLS 3.6.6 for host builds, fetched and checked by `tools/fetch-mbedtls.sh` (Loop 004); on the device, the copy inside ESP-IDF | Apache-2.0 OR GPL-2.0-or-later | Build-time only, not committed |
| `firmware/patches/` and `firmware/overlay/` (Loop 003): changes and additions to CrossPoint, only used inside the combined firmware | GPL-3.0-or-later ([firmware/LICENSE](../firmware/LICENSE)) | In repository |
| CrossPoint Reader and the FreeInk SDK, fetched at pinned commits by `firmware/build.sh` | MIT (both), plus their third-party parts (section 3) | Build-time only, not committed |
| Combined X4 Pro firmware binary (RC1, Loop 005) | **GPLv3** because it links wolfSSL 5.7.2 (GPL-2.0-or-later) | Not published. `firmware/release.sh` packs it with its corresponding source (Pocket Brain, CrossPoint, FreeInk SDK, PlatformIO libraries as compiled); see [release-candidate.md](release-candidate.md) |
| ArduinoJson 7.4.2 single header, vendored in `third_party/ArduinoJson/` for host builds (Loop 002) | MIT (license file kept next to it; checksum in [third_party/README.md](../third_party/README.md)) | In repository |
| ArduinoJson 7.4.2 for the firmware | MIT, fetched by PlatformIO (`lib_deps`) | Build-time only |
| PlatformIO platform (downloaded at build time, not committed) | Apache-2.0 (pioarduino platform-espressif32); the Arduino-ESP32 core it pulls is LGPL-2.1 | Build-time only |

The Loop 001 firmware skeleton links Arduino-ESP32 (LGPL-2.1). It is not distributed. Before any binary release, the LGPL obligations (allow relinking, provide the core's source or a written offer) must be met.

## 2. CrossPoint Reader

| Item | Finding | Source |
|---|---|---|
| Original CrossPoint code | MIT, "Copyright (c) 2025 CrossPoint Reader organization" | `LICENSE` (develop) |
| Scope of MIT | "covers original CrossPoint code, except where a file states other terms. Third-party code, fonts, icons, and data keep their own licenses." | `LICENSE` |
| Combined firmware binary | **GPLv3**: "The combined firmware executable uses GPLv3 because it includes wolfSSL." | `LICENSE`, `licenses/README.md` |
| Open questions named by CrossPoint | LPPL-licensed hyphenation patterns (Russian, Swedish, Ukrainian) and GPL compatibility; source requirements for some platform binary libraries | `licenses/README.md` |
| Inconsistency spotted | Its third-party table lists wolfSSL as "GPL-2.0-or-later", while the root LICENSE says GPLv3 and wolfSSL's own LICENSING says GPLv3 (with an optional GPLv2 election for listed exception software). Likely a stale table entry. | Cross-check |

## 3. CrossPoint dependencies (pinned versions)

| Library | Version | License | Copyleft? | Used for |
|---|---|---|---|---|
| bblanchon/ArduinoJson | 7.4.2 | MIT | No | JSON (likely useful for MCP) |
| greiman/SdFat | 2.3.1 | MIT | No | microSD FAT/exFAT |
| ricmoo/QRCode | 0.0.1 | MIT | No | QR codes (pairing) |
| bitbank2/PNGdec | 1.1.6 | Apache-2.0 | No | Images |
| bitbank2/JPEGDEC | commit `8628297` | Apache-2.0 | No | Images |
| bitbank2/AnimatedGIF | commit `67cfaca` | Apache-2.0 | No | Images |
| Links2004/arduinoWebSockets | 2.7.3 | LGPL-2.1 | Weak (library) | WebSockets |
| wolfSSL/Arduino-wolfSSL | 5.7.2 | **GPL-2.0-or-later** (commercial license available). Checked in Loop 005 on the copy that is compiled: its `LICENSING` says "GPLv2 (or at your option any later version)" and the source headers say "either version 2 … or (at your option) any later version". Its `library.json` says `GPL-2.0-only`, which contradicts both; the files win. Either way GPLv3 for the combined image is allowed | **Strong** | TLS / crypto |
| h2zero/NimBLE-Arduino | 2.5.1 | Apache-2.0 | No | BLE |
| espressif/arduino-esp32 | via platform 55.03.311 | LGPL-2.1 | Weak (library) | Framework |
| pioarduino/platform-espressif32 | 55.03.311 | Apache-2.0 | No | Build platform |
| Free-Ink/freeink-sdk (submodule, pinned `f588436`) | — | MIT (derived from the MIT OpenX4 E-Paper Community SDK; attribution in its NOTICE) | No | Display, input, fonts, UI for Xteink devices |

## 4. Consequences for Pocket Brain

1. **Reusing CrossPoint or FreeInk code as source files is compatible with MIT**, as long as their copyright notices are kept (a `NOTICE` file and the original headers).
2. **Linking wolfSSL makes the distributed firmware binary GPLv3 as a whole.** Pocket Brain's own source can stay MIT, but a release that includes wolfSSL must ship under GPLv3 terms, with complete corresponding source (including submodules and downloaded libraries, which a GitHub source archive omits).
3. **Superseded in Loop 002 by D-008/D-009** (owner direction: reuse CrossPoint, so the fork's binary is GPLv3). Original Loop 001 recommendation: avoid wolfSSL in Pocket Brain. Use the TLS stack that ships with ESP-IDF/Arduino-ESP32 (mbedTLS, Apache-2.0) if TLS is needed. MCP over the local network can start with a pairing token over plain HTTP on the LAN, then add TLS. That keeps the whole firmware permissive (MIT + Apache-2.0 + LGPL-2.1 framework).
4. **LGPL-2.1 parts (Arduino-ESP32, arduinoWebSockets)** need a relinking path for binary releases. Ship the object files or the full build recipe with every release.
5. **Fonts, icons and hyphenation data** have their own licenses. Audit each one before reuse, and keep the LPPL patterns out until their compatibility is settled.
6. **Pin everything.** Use exact versions or commits, as CrossPoint does. Each release generates a license bundle (CrossPoint does this with `scripts/build_release_license.py`).

## 5. Checklist before the first binary release

- [ ] Final dependency list with exact versions and licenses
- [ ] `NOTICE` with every attribution
- [ ] Decision on wolfSSL (avoid it, or release under GPLv3 with full source)
- [ ] LGPL relinking material
- [ ] Font and asset licenses checked
- [ ] Release built from a tagged commit with submodules included in the source bundle
