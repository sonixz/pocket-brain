# RC6 firmware: the web portal inside the X4 Pro image

> Loop 022 · 2026-12-18 · Firmware 0.7.0, tag `rc6`.
> **Built and checked on a computer. Nothing was flashed, and no part of this firmware has run on a reader.** No backup, erase, reset, eFuse or serial-port action was taken; no GitHub Release or tag was made.
> Each claim is marked **Established** (seen in a file, a command or a CI run, cited), **Hypothesis** (believed, not checked) or **Unknown**.

Related: [web-portal.md](web-portal.md) (what the portal is) · [firmware-releases.md](firmware-releases.md) (the release folder and its manifest) · [rc6-readiness.md](rc6-readiness.md) (the Hub stream's audit of 2026-12-18, written before this build) · [x4pro-flash-map.md](x4pro-flash-map.md) · [x4pro-update-procedure.md](x4pro-update-procedure.md).

## 1. The answer in one paragraph

**RC6 is now a firmware.** It is RC5 with the web portal of Loops 014 and 016 added: the same pinned CrossPoint, the same partitions, the same way to install. `firmware/release.sh rc6` makes a release folder that Pocket Hub's own checker accepts: an ESP32-S3 app image of 5,842,992 bytes for offset 0x10000, a manifest that says it may replace `rc5` on an X4 Pro, and SHA-256 sums.

What that proves, and what it does not:

| Question | Answer | Status |
|---|---|---|
| Does it compile and fit? | Yes: 5,842,992 bytes, 710,608 under the 6,553,600-byte gate | **Established** (section 4) |
| Is the build reproducible? | Yes on this computer: two builds in two folders give the same bytes. CI: two builds on GitHub's runner give the same image as here (SHA-256 928d8908…70ac07) and the same ELF digest (run 50343724539) | **Established** (section 7) |
| Is the page in the image the page of the repository? | Yes: the image holds the committed gzip file once, and it unpacks to `portal.html` byte for byte | **Established** (section 3) |
| Does the portal's code work? | On a computer, yes: the same library and the same page bytes pass the host tests, the simulator's curl script and a browser test | **Established** (section 9) |
| Is the release folder valid for Pocket Hub? | Yes: `verify-release` accepts it and `import-release` lists it | **Established** (section 7) |
| Does it start on the reader? Does the portal work there? | **Not known.** Nothing was tried on a reader | **Unknown** (section 10) |

So RC6 is *installable* in the sense of the release contract: a verified image for the right hardware and the right slot. It is **not** known to work. Of the firmware-only code, the card store is tested on a computer against a stand-in for the card; the server's wiring and the screen were compiled and read, never run.

## 2. What RC6 is made of

```mermaid
---
title: How the RC6 image is made (scope: firmware/build.sh and firmware/release.sh at Loop 022) · Last reviewed: 2026-12-18
---
flowchart TD
  lock["crosspoint.lock: pinned commits, size gate, build date"] --> fetch["fetch CrossPoint and the FreeInk SDK at those commits"]
  fetch --> patches["3 patches, 5 files: menu row, dispatch, English and French texts"]
  patches --> overlay["overlay: 8 new files, the screen, the server, the card store"]
  overlay --> libs["copy 6 libraries: pb_core, pb_mcp, pb_memory, pb_tls, pb_ui, pb_portal"]
  page["portal.html and its committed gzip file"] --> embed["embed_page.py: unpack, compare, hash, write a source file"]
  embed --> libs
  libs --> pio["pio run -e x4pro, compile only"]
  pio --> gate{"under 6,553,600 bytes?"}
  gate -- no --> stop["the build fails"]
  gate -- yes --> bin["firmware.bin and its SHA-256"]
  bin --> release["release.sh: source bundle, build-info, manifest, SHA256SUMS, verify-release"]
```

*The build from the lock file to the release folder. New in RC6: the sixth library and the page's embedding step. Nothing in this chain uploads or opens a port.*

| Part | What | Changed since RC5? | Source |
|---|---|---|---|
| CrossPoint | commit `ebccd997ba873d83fd23da11cb7820085d55e247` | No | `firmware/crosspoint.lock` |
| FreeInk SDK | commit `f588436f25c226d4d9e9de53ab042d1871a885ac` | No | same |
| Build date in the image | 2026-12-18 00:00:00 UTC (`1797552000`) | Yes, as for each release candidate | same |
| Patches to CrossPoint | 3 patches, the same 5 files | Only `0003`: ten new texts for the portal screen, one changed, in English and French | `firmware/patches/`, `firmware/scripts/check-patches.sh` |
| Overlay | 8 new files, none replacing a CrossPoint file | `PocketBrainService`, `HalNoteStore`, `PocketBrainActivity` changed; the Pocket Habit screen is untouched. `HalNoteStore.cpp` is also tested on a computer since this loop | `firmware/overlay/` |
| Pocket Brain libraries | `pb_core`, `pb_mcp`, `pb_memory`, `pb_tls`, `pb_ui`, **`pb_portal`** | `pb_portal` added; `pb_memory` gains two calls; `pb_mcp` only its version text | `lib/` |
| The portal's page | `portal.html`, 151,888 bytes; in the image as 42,742 bytes of gzip | New | `lib/pb_portal/web/` |
| Tools | PlatformIO Core 6.2.0; the packages listed in the folder's `build-info.json` | No | `build-info.json` |

## 3. Dependencies

**RC6 adds no third-party code and changes no SDK setting.** **Established**:

- The list of third-party libraries PlatformIO resolves for the build is the same for the RC5 control build and for RC6 (32 entries; `ls .pio/libdeps/x4pro` of both builds, compared with `diff`).
- `lib/pb_portal` includes only the C++ standard library, ArduinoJson (already linked for MCP) and the other Pocket Brain libraries. Its SHA-256 is `pb_mcp`'s own; its JSON is ArduinoJson.
- **No compressor on the reader.** The page is compressed beforehand and committed (D-052). The build runs `tools/pbportal/embed_page.py`, which uses Python's standard library only; PlatformIO already needs Python.
- **No SDK option changed.** The ESP-IDF libraries are prebuilt; RC6 uses `esp_https_server` as RC5 does and sets one field of its configuration at run time (`max_req_hdr_len`, section 6).
- **Licences are unchanged**: `pb_portal` is MIT like the other libraries; the combined image stays GPL-3.0 because of wolfSSL ([third-party-licenses.md](third-party-licenses.md)). The page has no library and no font of its own.

The page inside the image, checked on the image itself (**Established**, `firmware.bin` of this build):

| Check | Result |
|---|---|
| The committed `portal.html.gz` (42,742 bytes) appears in the image | once, at file offset `0x131bcc` |
| Those bytes, unpacked | are `portal.html`, byte for byte (151,888 bytes) |
| The two hashes of the page's policy (its one script, its one style) | both present in the image, absent from the RC5 control image |
| The policy made from them | equals the one `page_from_html` makes from the page's text (`test_portal`), and Chromium runs the page under it (`make portal-page-firmware`) |

To see that page on a computer, served from the same bytes as the image holds:

```sh
make sim SIM_ARGS="--portal-page @firmware"
# type `portal` in the simulator's terminal, open the link it prints, accept the certificate warning
```

Tried as written on 2026-12-18, with the default folders: the simulator starts, `portal` prints a link, and headless Chromium opens it. The page arrives as gzip (`Content-Encoding: gzip`, 151,888 bytes once unpacked), signs in from the link, drops the code from the address bar, lists the notes and opens one in the editor.

## 4. Flash: partitions, offsets, size

**RC6 changes nothing in the flash layout, and installs like RC5**: one write of `firmware.bin` at `0x10000`. **Established** from the code and the manifest; the layout below is the owner's unit as read offline in Loop 003 ([x4pro-flash-map.md](x4pro-flash-map.md)).

| Region | Offset | Size | An RC6 install |
|---|---|---|---|
| Bootloader (vendor) | `0x0` | — | kept |
| Partition table | `0x8000` | `0xC00` | kept |
| `nvs` | `0x9000` | `0x5000` | kept. RC6 adds **no** key: the portal's session lives in RAM only. The identity and the agents' tokens stay in namespace `pocketbrain` |
| `otadata` | `0xE000` | `0x2000` | kept (it selects `app0`) |
| `app0` | `0x10000` | `0x7E0000` on the stock table | **`firmware.bin` written here** |
| `app1`, `littlefs`, `coredump` | `0x7F0000` and above | — | kept |
| eFuses | — | — | never |

The size gate is the smaller slot: CrossPoint's own table gives the app `0x640000` (6,553,600 bytes), the stock table `0x7E0000`. The build fails at 6,553,600 (`MAX_APP_BYTES`).

| | RC5 (control build) | RC6 | Difference |
|---|---|---|---|
| `firmware.bin` | 5,738,624 | 5,842,992 | +104,368 (+1.8 %) |
| Room left under the gate | 814,976 | 710,608 (10.8 % of the slot) | |
| Code (`.flash.text`) | 3,160,056 | 3,214,936 | +54,880 |
| Read-only data (`.flash.rodata`) | 2,434,368 | 2,483,856 | +49,488, of which the page is 42,742 |
| Code in RAM (`.iram0.text`) | 105,923 | 105,923 | 0 |
| App description (`.flash.appdesc`) | 256 | 256 | 0 |

**Established**: `xtensa-esp32s3-elf-size -A` on both ELF files, built on the same computer in the same session. The control build gave RC5's own digest, `38d2d568…6cac26`, so the comparison starts from the firmware on the owner's reader.

The image header (magic, 7 segments, flash mode, entry point, chip id 9 = ESP32-S3) is **byte for byte the control build's** (its 24 bytes compared). The app description's text is the same too: `ee57070` / `arduino-lib-builder` / ESP-IDF `v5.5.5`. It comes from the prebuilt libraries and RC6 leaves it alone (D-055, section 8). One field of the description differs, as it must: the SHA-256 of the build's own ELF file, 32 bytes at offset 176 of the image, equal in both builds to the digest of `firmware.elf`.

On the card, RC6 creates two folders when first needed, both outside the notebook's five folders and never indexed: `.pocketbrain/history/` (versions the portal replaced) and `.pocketbrain/trash/` (notes it removed). The portal cannot erase from either; they grow until someone empties them on a computer.

## 5. RAM and TLS

| Fact | Value | Status |
|---|---|---|
| Static RAM (`.dram0.data` + `.dram0.bss`) | 114,227 bytes in both builds: **no change** | **Established** (`size -A`) |
| The page in RAM | one copy of 42,742 bytes made when the server starts, and one more for each time the page is sent; blocks of that size go to PSRAM | **Established** from the code; the PSRAM placement follows the SDK's 4,096-byte threshold (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`) and is a **hypothesis** until read on the reader |
| A request body | up to 132,096 bytes for the portal (64 KB for an agent), in PSRAM for the same reason; parsed under the existing `PreferPsram` guard | same |
| Request headers | a buffer of up to 2,048 bytes while a request is read (1,024 in RC5) | **Established** from the code |
| The portal's own objects (session, back-off table, idle timer) | small, allocated once | **Established** from the code; the byte count on the reader is **unknown** |
| TLS | unchanged: one connection at a time, 16 KB record buffers each way, about 45 KB of internal RAM for a handshake | **Established** for RC5 ([web-portal.md](web-portal.md) §4.2); unchanged code |
| Server task stack | 10 KB, unchanged. The portal's handlers keep their data on the heap; the largest local buffer in `lib/pb_portal` is 40 bytes | **Established** by reading; the stack's high-water mark with the portal is **unknown** |
| Free internal RAM with the portal open, and during a 64 KB write | — | **Unknown**: to be read on the reader's Ready screen, which shows it |

## 6. What the firmware does differently from RC5

Everything else is RC5's behaviour, from unchanged code.

| Change | What a person or an agent sees | Decision |
|---|---|---|
| A third door, `/portal`, on the same server | the owner's browser signs in with a code shown on the reader | D-040 to D-050 |
| A **Web portal** entry in the Pocket Brain menu and a screen for it | code in large type, address, QR code, « not for a public Wi-Fi », the certificate's SHA-256 fingerprint to compare with the browser's, sign-in status, minutes left, New code, Disconnect. Leaving the screen signs the browser out | D-053, D-041, D-042 |
| **The server stops by itself** after 15 quiet minutes | the Pocket Brain screen closes; an agent that calls less often than that finds the server gone | D-042, D-054 |
| The search index follows what the portal writes | an agent's search finds a note the owner just edited in the browser, and no longer finds one moved to the trash | `MemoryEngine::note_written`, `note_removed` |
| A note left under its temporary name by a power cut comes back by itself | after a cut during a replace, the note is there at the next start | D-056 |
| A note being created is written as `<note>.part` first (was `.tmp`) | nothing, unless the card is read on a computer after a cut | D-056 |
| A request body that stops arriving is dropped after three silent waits of 5 s | a stalled client no longer holds the only connection for ever; this also applies to agents | hardening, Loop 022 |
| mDNS says `portal=/portal` next to `path=/mcp` | a client on the network can tell the reader has a portal | Loop 022 |
| Version text `0.7.0` | in MCP's `serverInfo` and, for a signed-in client, in the portal's session answer | D-051 |

The limits a client meets (**Established** from the code):

| Limit | Value |
|---|---|
| Connections served at once | 1; a second one waits or pushes the first out |
| Request headers, all together | 2,048 bytes, then 431 |
| Body of a portal request / of an agent request | 132,096 / 65,536 bytes, then 413 |
| A note written through the portal | 65,536 bytes |
| Sign-in code | 8 characters, one use, 120 seconds, 5 wrong tries |
| Browser session | one at a time; ends after 15 quiet minutes or 8 hours, on Disconnect, or when the server stops |
| Names the portal answers to | `pocketbrain.local:8765` and the reader's IP address with `:8765`; any other `Host` gets 421 |

## 7. The artifact

```sh
PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6 /path/to/work   # from a clean commit; compiles and packs, never uploads
```

The folder `build/release/pocket-brain-x4pro-rc6/`, made here from commit `840350b` (**Established**, this session):

| File | Bytes | SHA-256 |
|---|---|---|
| `firmware.bin` | 5,842,992 | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| `firmware.elf` | 119,226,272 | `e825bb3f2f64916a1124b3414feabe6d1a3728eda573b10083e398cc8416d60e` |
| `build-info.json` | 1,099 | `4f8aba5e7a3f0a42af30b949c4dbefe977e334720323d9fcfc8d4eb9404fc04b` |
| `pocket-brain-x4pro-rc6-source.tar.gz` | 86,145,365 | `e198693672df2f9f1485c1f8a3e603b46bbf8e7d92bb5d0d55c974441f12b8e2` |
| `pocket-brain-firmware.json` | 1,634 | `badf69eb7c23bed13277b44813c27fdddd474cfacc59d2061665d092f89f074c` |

`firmware.bin` and `firmware.elf` depend on the firmware's sources and on the lock file only. The three other files name the Pocket Brain commit and change with every commit, also one that touches only a document: compare the image's digest, not the folder's.

The manifest `pocket-brain-firmware.json` (format `pocket-brain-firmware/1`, made by Pocket Hub's own code from the folder's files):

| Field | Value |
|---|---|
| `tag` / `version` / `channel` | `rc6` / `0.7.0` / `rc` |
| `image.file`, `image.bytes`, `image.offset` | `firmware.bin`, 5,842,992, `0x10000` |
| `image.sha256` | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| `hardware` | board `xteink-x4pro`, chip `esp32s3`, flash 16,777,216 bytes, app offset `0x10000`, app at most 6,553,600 bytes |
| `install.method` | `app-only`; keeps bootloader, partition-table, nvs, otadata, littlefs |
| `upgrade_from` | `["rc5"]` |
| `provenance` | FreeInk SDK commit, build date `1797552000`, PlatformIO Core 6.2.0, `built_by: release.sh` |
| `pocket_brain_commit` / `crosspoint_commit` | `840350b…` / `ebccd997ba87…` |

How to check a folder, on any computer (**Established**: all three run here, all three passed):

```sh
cd build/release/pocket-brain-x4pro-rc6 && sha256sum -c SHA256SUMS
PYTHONPATH=hub python3 -m pocket_hub verify-release build/release/pocket-brain-x4pro-rc6
PYTHONPATH=hub python3 -m pocket_hub import-release --data-dir /a/scratch/folder build/release/pocket-brain-x4pro-rc6
```

**Reproducible.** The image depends on the sources and the lock file, not on the folder, the clock or the Pocket Brain commit (**Established** for the rows below):

| Build | Where | SHA-256 of `firmware.bin` |
|---|---|---|
| RC5 control build, before any change | this computer, folder `base` | `38d2d568cac421d6e140cc3c55a5d5d3e9657d22d322688f6bca9a8b976cac26` |
| RC6, `release.sh rc6` from the clean commit `840350b` | this computer, folder `rc6-rel3` | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| RC6, `build.sh`, a fresh folder, tree with later document edits | this computer, folder `rc6-b3` | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| RC6, `release.sh rc6` in CI, pull request merge commit `e35a6df` | GitHub Actions, run 50343724539, `build/crosspoint` | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| RC6, the second build of the same CI job | GitHub Actions, same run, `build/crosspoint-b` | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |

**What the folder is not.** It holds no bootloader and no partition table: it is not a full-flash image and cannot restore a reader. Its image is for an X4 Pro that runs RC5. It is a workflow artifact and a local folder; **no GitHub Release exists** and none was drafted.

A build with `-DPB_PORTAL_TRASH=0` (a portal that cannot remove a note) was also compiled: it compiles and fits (5,842,976 bytes, 12 bytes less code), SHA-256 `1be87cdc…c88396`. It has another digest and is not the release.

## 8. For Pocket Hub

The Hub stream wrote what it needs in [rc6-readiness.md](rc6-readiness.md) §7. Answer, item by item:

| Asked | Answer |
|---|---|
| A `firmware/release.sh rc6` folder from a clean commit, with `PB_RELEASE_UPGRADE_FROM=rc5` | **Done** (section 7). CI makes it on every pull request of this branch and uploads it as the artifact `pocket-brain-x4pro-rc6-<commit>` |
| The image under 6,553,600 bytes | **Done**: 5,842,992 |
| The portal's version string in the image's app description | **Not done, on purpose** (D-055). The bootloader reads that structure before it starts the application, and nothing here can be tried on a reader. The version is in the manifest; a running reader says `0.7.0` to a signed-in portal client (`firmware` in the session answer) and to a paired agent (`serverInfo.version`) |
| Nothing else: manifest, `SHA256SUMS`, provenance come from `release.sh` | **Unchanged**: `release.sh` is the Hub stream's file; only its default tag moved from `rc5` to `rc6` |

What the Hub stream should know, and decides for itself (no file under `hub/` was changed here, and its tests pass unchanged: 202 tests, 2 skipped, as on the Hub stream's branch):

- **Its Firmware page shows a card « RC6: Not a firmware yet ».** That is true on its branch and stops being true where this loop is merged.
- **A reader does not say its tag, but its image says which build it is.** The firmware knows `0.7.0`, not `rc6`, and the description's version text is the same in every release. The description also holds the SHA-256 of the build's ELF file: 32 bytes at offset 176 of the image, inside the first 512 bytes Pocket Hub already reads. That digest is in each release's manifest and `SHA256SUMS` as the `firmware.elf` entry (**Established** on the RC5 control build, `3afbe0d2…`, and on RC6, `e825bb3f…`). So the release on a reader can be told from the start of `app0` in a backup, with no change to the firmware. Pocket Hub does not read that field today; whether it should is the Hub stream's decision.
- **RC6 was never run on a reader.** A real install is still the four phases of D-063, each with the owner's go, and RC6's first start is itself a test (section 10).
- **The portal's API for the Hub is unchanged** from Loops 014 and 016 ([web-portal-api.md](web-portal-api.md)); the firmware serves the same routes as the simulator, from the same library.

## 9. What was checked

| Check | Result | What it showed |
|---|---|---|
| Control build of the unchanged sources, `firmware/build.sh` | **passed** | 5,738,624 bytes, SHA-256 `38d2d568…6cac26`: RC5's own digest, so the comparison starts from the firmware on the owner's reader. |
| `PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6` from the clean commit `840350b` | **passed** | Exit 0, 5,842,992 bytes under the 6,553,600 gate, SHA-256 `928d8908…70ac07`, no compiler warning line in the log and no object taken from a cache; the script's own `verify-release` step says « compatible with the X4 Pro ». |
| A second build in another folder, `firmware/build.sh` | **passed** | The same `firmware.bin` and the same `firmware.elf` (`e825bb3f…16d60e`), built in a fresh folder with no object cache, from a tree whose documents had changed since the commit. |
| A build with `-DPB_PORTAL_TRASH=0` | **passed** | Exit 0 in a fresh folder; 5,842,976 bytes, 12 bytes less code than the release, SHA-256 1be87cdc2f60b820a21367f2653259a2a736015c1a2cf93821689d0712c88396. It is not the release. That a portal without a remover offers no delete is shown by test_portal (a service with no remover lists four features). |
| `sha256sum -c SHA256SUMS` in the release folder | **passed** | Five files of five. |
| `python -m pocket_hub verify-release`, by hand | **passed** | Board, chip, flash size, offset, size, method, kept regions and the image's own chip id: all « ok ». |
| `python -m pocket_hub import-release` into a scratch data folder | **passed** | « release rc6 verified and kept as a local build »; the folder is listed under `firmware/rc6`. |
| The image read with a script | **passed** | The committed gzip file is in it once, at `0x131bcc`, and unpacks to `portal.html`; both policy hashes and the page's SHA-256 are in it and not in the control image; `0.7.0` is in it and `0.6.0` is not; the 24-byte header and the description's text equal the control build's; the description's ELF digest equals `sha256(firmware.elf)` in both builds. |
| Sections of both ELF files, `xtensa-esp32s3-elf-size -A` | **passed** | Code +54,880 bytes, read-only data +49,488, RAM-resident code and static RAM unchanged. |
| Third-party libraries of both builds, `ls .pio/libdeps/x4pro` compared | **passed** | 32 entries, identical. |
| `firmware/scripts/check-patches.sh` | **passed** | Every patched file is on the allowed list (5 files); the regenerated texts patch applies to a pristine CrossPoint copy. |
| `make test` (g++ 13, C++17, ASan and UBSan) | **passed** | 1,749 checks, 0 failures (test_core 55, test_mcp 209, test_memory 257, test_tls 49, test_ui 178, test_portal 849, test_hal_note_store 152); `test_portal` replays 8 contract files (126 exchanges) and now checks the embedded page and the index after each portal write; then 8 tests of the flash-image tool, 19 of the exchange tool, 12 of the page-embedding tool and 18 Node tests of the page's logic (Node 20.20.2). |
| The store test checked by breaking the store on purpose | **passed** | Eight faults put into copies of `HalNoteStore.cpp`, one at a time: all eight make the test fail. The first version of the test missed two (a short write accepted, a removal reported done when it failed); it was strengthened with a full card. |
| `make e2e` | **passed** | The agent script unchanged, and 20 portal steps with curl over pinned HTTPS. Step 19 starts the simulator on the embedded page: 42,742 bytes sent with `Content-Encoding: gzip`, 151,888 after unpacking, the same policy as the text page. Step 20: the certificate fingerprint the device shows is the one OpenSSL reads from the served certificate. |
| `make portal-page-firmware` and `make portal-page` | **passed** | Headless Chromium 159 against the final simulator: 90 checks with the embedded page, 89 with the text page, 0 failures. Optional tool, not in CI. |
| `make lint`, `make tidy`, `make format-check`, `make scan` | **passed** | Strict compile of every file including the store test, clang-tidy 19, clang-format 19.1.7, the public-safety scan (453 files clean). |
| `make site` | **passed** | `make site` builds the devlog site with the Loop 022 page and its picture: 89 files. An earlier run in this loop failed because the index linked a page that did not exist yet. |
| Pocket Hub's own tests, `make hub-test` | **passed** | 202 tests, 2 skipped, as on the Hub stream's branch. `git diff` against that branch's commit (`b8f16b6`) on `hub/`: empty. |
| GitHub Actions on the pull request | **passed** | Run 50343724539 on commit `f4b0d8f`: six jobs green. Host job: 1,749 checks, 18 Node tests with Node 22.23.5, both end-to-end scripts (20 portal steps, the fingerprint compared with OpenSSL), scan 453 files, site 89 files. Firmware job: `release.sh rc6` and a second build give the image `928d8908…70ac07` and the ELF `e825bb3f…`, as on this computer; the folder is the workflow artifact `pocket-brain-x4pro-rc6-e35a6df…` (139,353,296 bytes). Pocket Hub on Ubuntu and Windows, the firmware skeleton and gitleaks: green. The commit that records this result changes documents only. |
| The firmware's server wiring and the Web portal screen | **not_run** | Compiled for the reader and read. No test on a computer: they need the reader's HTTPS server, Wi-Fi and panel. |
| Firefox, Safari, a real phone | **not_run** | Only headless Chromium is available here. |
| Anything on a reader | **not_run** | Forbidden in this mission. RC6 never started on a reader; section 10 lists what only a reader can show. |

## 10. Before and at a first install: what only a reader can show

Each line needs the owner's go for that exact action. None was done.

1. **That RC6 starts.** The image header and the app description equal RC5's, and the layout is unchanged; that is the ground for expecting it to start, not a proof.
2. **That RC5's functions still work**: the agent server, pairing, Pocket Habit. Their code is unchanged except where section 6 says so.
3. **The Web portal screen**: that the code, the address, the QR code, the three notes and the fingerprint's lines fit the panel, in English and French, and that the QR code scans.
4. **Signing in from a phone and from a computer**: the certificate warning, the fingerprint on the screen against the one the browser shows behind that warning, the code typed and the code scanned, Chrome, Firefox and Safari against one connection at a time, and the size of their request headers against the 2,048-byte limit.
5. **RAM**: the Ready screen's free internal memory and largest block, with the portal open, while the page loads, and during a 64 KB write.
6. **Time**: how long the page takes to load (43 KB over TLS, one handshake per request) and how long a click takes.
7. **The card**: a create, a replace, a move to the trash and a restore; then the same card read on a computer.
8. **A power cut during a replace**, on a note that does not matter, to see the note come back at the next start (D-056). On a computer the store's own file passes that test against a stand-in for the card, at every step of the write; what SdFat and a real card do at a cut is what remains to be seen.
9. **The idle stop**: 15 quiet minutes, then the screen closes; that a busy agent keeps the server up and a quiet one does not.
10. **A way back**: a verified backup before the write, and RC5's image at hand (D-063).
