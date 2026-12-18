# RC6 firmware: the web portal inside the X4 Pro image

> Loops 022 and 022a · 2026-12-18 · Firmware 0.7.0, tag `rc6`.
> **Every figure below is the Loop 022a build's.** It replaces the image Loop 022 built (`928d8908…70ac07`), which was never published or installed: see section 7.
> **Built and checked on a computer. Nothing was flashed, and no part of this firmware has run on a reader.** No backup, erase, reset, eFuse or serial-port action was taken; no GitHub Release or tag was made.
> Each claim is marked **Established** (seen in a file, a command or a CI run, cited), **Hypothesis** (believed, not checked) or **Unknown**.

Related: [web-portal.md](web-portal.md) (what the portal is) · [firmware-releases.md](firmware-releases.md) (the release folder and its manifest) · [rc6-readiness.md](rc6-readiness.md) (the Hub stream's audit of 2026-12-18 and, in its §8, what Pocket Hub did with the Loop 022 folder) · [x4pro-flash-map.md](x4pro-flash-map.md) · [x4pro-update-procedure.md](x4pro-update-procedure.md).

## 1. The answer in one paragraph

**RC6 is now a firmware.** It is RC5 with the web portal of Loops 014 and 016 added: the same pinned CrossPoint, the same partitions, the same way to install. `firmware/release.sh rc6` makes a release folder that Pocket Hub's own checker accepts: an ESP32-S3 app image of 5,846,832 bytes for offset 0x10000, a manifest that says it may replace `rc5` on an X4 Pro, and SHA-256 sums.

What that proves, and what it does not:

| Question | Answer | Status |
|---|---|---|
| Does it compile and fit? | Yes: 5,846,832 bytes, 706,768 under the 6,553,600-byte gate | **Established** (section 4) |
| Is the build reproducible? | Yes on this computer: three builds in three folders give the same bytes. CI: two builds on GitHub's runner give the same image as here (SHA-256 `c1943c59…b9d5b2`, run 50378504895) | **Established** (section 7) |
| Is the page in the image the page of the repository? | Yes: the image holds the committed gzip file once, and it unpacks to `portal.html` byte for byte | **Established** (section 3) |
| Does the portal's code work? | On a computer, yes: the same library and the same page bytes pass the host tests, the simulator's curl script and a browser test | **Established** (section 9) |
| Is the release folder valid for Pocket Hub? | Yes: `verify-release` accepts it and `import-release` lists it | **Established** (section 7) |
| Does it start on the reader? Does the portal work there? | **Not known.** Nothing was tried on a reader | **Unknown** (section 10) |

So RC6 is *installable* in the sense of the release contract: a verified image for the right hardware and the right slot. It is **not** known to work. Of the firmware-only code, the card store is tested on a computer against a stand-in for the card; the server's wiring and the screen were compiled and read, never run.

## 2. What RC6 is made of

```mermaid
---
title: How the RC6 image is made (scope: firmware/build.sh and firmware/release.sh at Loops 022 and 022a) · Last reviewed: 2026-12-18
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
| Patches to CrossPoint | 3 patches, the same 5 files | Only `0003`: thirteen new texts (ten for the portal screen, three for the automatic stop) and one removed (the Ready screen now uses Pocket Habit's « Tap the screen for the menu »), in English and French | `firmware/patches/`, `firmware/scripts/check-patches.sh` |
| Overlay | 8 new files, none replacing a CrossPoint file | `PocketBrainService`, `HalNoteStore`, `PocketBrainActivity` changed; the Pocket Habit screen is untouched. `HalNoteStore.cpp` is also tested on a computer since this loop | `firmware/overlay/` |
| Pocket Brain libraries | `pb_core`, `pb_mcp`, `pb_memory`, `pb_tls`, `pb_ui`, **`pb_portal`** | `pb_portal` added; `pb_memory` gains two calls; `pb_mcp` its version text and a way to complete its `instructions` | `lib/` |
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
| The committed `portal.html.gz` (42,742 bytes) appears in the image | once, at file offset `0x131568` |
| Those bytes, unpacked | are `portal.html`, byte for byte (151,888 bytes) |
| The two hashes of the page's policy (its one script, its one style) | both present in the image, absent from the RC5 control image |
| The policy made from them | equals the one `page_from_html` makes from the page's text (`test_portal`), and Chromium runs the page under it (`make portal-page-firmware`) |

To see that page on a computer, served from the same bytes as the image holds:

```sh
make sim SIM_ARGS="--portal-page @firmware"
# type `portal` in the simulator's terminal, open the link it prints, accept the certificate warning
```

The automatic stop on the simulator (**Established**, tried as written with the default folders on 2026-12-18): `make sim SIM_ARGS="--idle-stop-minutes 15"` starts it as a reader with nothing chosen; `idle` shows the setting and `idle 60` changes it, as the Ready menu does; an agent paired with `tools/pb-pair.sh` then reads the new rule at `initialize`. Without the option the simulator never stops on its own, as before.

## 4. Flash: partitions, offsets, size

**RC6 changes nothing in the flash layout, and installs like RC5**: one write of `firmware.bin` at `0x10000`. **Established** from the code and the manifest; the layout below is the owner's unit as read offline in Loop 003 ([x4pro-flash-map.md](x4pro-flash-map.md)).

| Region | Offset | Size | An RC6 install |
|---|---|---|---|
| Bootloader (vendor) | `0x0` | — | kept |
| Partition table | `0x8000` | `0xC00` | kept |
| `nvs` | `0x9000` | `0x5000` | kept. RC6 adds **one** key, `idle_min` (two bytes, namespace `pocketbrain`): the owner's automatic stop (D-054). It is written only when he changes it on the screen; RC5 neither reads nor writes it, so going back to RC5 leaves it there, unused. The portal's session lives in RAM only. The identity and the agents' tokens stay where they are |
| `otadata` | `0xE000` | `0x2000` | kept (it selects `app0`) |
| `app0` | `0x10000` | `0x7E0000` on the stock table | **`firmware.bin` written here** |
| `app1`, `littlefs`, `coredump` | `0x7F0000` and above | — | kept |
| eFuses | — | — | never |

The size gate is the smaller slot: CrossPoint's own table gives the app `0x640000` (6,553,600 bytes), the stock table `0x7E0000`. The build fails at 6,553,600 (`MAX_APP_BYTES`).

| | RC5 (control build) | RC6 | Difference |
|---|---|---|---|
| `firmware.bin` | 5,738,624 | 5,846,832 | +108,208 (+1.9 %) |
| Room left under the gate | 814,976 | 706,768 (10.8 % of the slot) | |
| Code (`.flash.text`) | 3,160,056 | 3,217,636 | +57,580 |
| Read-only data (`.flash.rodata`) | 2,434,368 | 2,484,880 | +50,512, of which the page is 42,742 |
| Code in RAM (`.iram0.text`) | 105,923 | 105,923 | 0 |
| App description (`.flash.appdesc`) | 256 | 256 | 0 |

**Established**: `xtensa-esp32s3-elf-size -A` on both ELF files, built on the same computer. The control build gave RC5's own digest, `38d2d568…6cac26`, so the comparison starts from the firmware on the owner's reader.

Against the image Loop 022 built (5,842,992 bytes): +3,840 bytes in the file; code +2,700, read-only data +1,024, static RAM 0. That is the setting, its three texts in two languages and the two sentences for agents.

The image header (magic, 7 segments, flash mode, entry point, chip id 9 = ESP32-S3) is **byte for byte the control build's** (its 24 bytes compared). The app description's text is the same too: `ee57070` / `arduino-lib-builder` / ESP-IDF `v5.5.5`. It comes from the prebuilt libraries and RC6 leaves it alone (D-055, section 8). One field of the description differs, as it must: the SHA-256 of the build's own ELF file, 32 bytes at offset 176 of the image, equal in both builds to the digest of `firmware.elf`.

On the card, RC6 creates two folders when first needed, both outside the notebook's five folders and never indexed: `.pocketbrain/history/` (versions the portal replaced) and `.pocketbrain/trash/` (notes it removed). The portal cannot erase from either; they grow until someone empties them on a computer.

## 5. RAM and TLS

| Fact | Value | Status |
|---|---|---|
| Static RAM (`.dram0.data` + `.dram0.bss`) | 114,227 bytes in RC5's control build and in this one: **no change** | **Established** (`size -A`) |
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
| **The server stops by itself** after a quiet time: 15 minutes unless the owner chose otherwise | the Pocket Brain screen closes; an agent that calls less often than that finds the server gone. Section 6.1 | D-042, D-054 |
| An **Automatic stop** entry in the Ready menu, and a line for it on the Ready screen | the owner chooses 15 minutes, 30 minutes, 1 hour, 2 hours or none; « none » is RC5's rule | D-054 |
| MCP's `instructions` are completed with the rule of the moment | an agent reads, at `initialize`, when the server stops by itself and what to do when it no longer answers | D-054 |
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
| The server's own quiet time | the owner's setting on the reader: 15 (default), 30, 60 or 120 minutes, or none |
| Names the portal answers to | `pocketbrain.local:8765` and the reader's IP address with `:8765`; any other `Host` gets 421 |

### 6.1 For an agent (MCP client): what changes between RC5 and RC6

**In one sentence: by default, an RC6 reader closes its server after 15 minutes in which no agent called with a valid token, no signed-in browser asked for anything and nobody touched the screen; RC5 never did.** The owner can choose a longer time, or none, on the reader (D-054: the direction is his, of 2026-12-18; the choices offered are proposed).

| | RC5 (on the owner's reader today) | RC6 as Loop 022 built it (replaced) | RC6, this build |
|---|---|---|---|
| The server stops by itself | never: it runs while the Pocket Brain screen is open | after 15 quiet minutes, always | after the owner's setting: 15 minutes by default, 30, 60 or 120 minutes, or never |
| What counts as activity | — | a call to `/mcp` with a valid token that is answered 200; a sign-in or a request of the signed-in browser; a key press or a tap on the screen | the same |
| What does not | — | a request without a valid token; a refused request; a look at the portal's session status | the same |
| What the agent is told | nothing | nothing | the rule of the moment, in the `instructions` of `initialize` and of `server/discover` |
| What a stopped server looks like | — | the reader leaves Wi-Fi: a connection times out and `pocketbrain.local` no longer resolves (read in the code, not observed on a reader) | the same |
| To reach the reader again | the owner opens Pocket Brain | the same | the same. **The token still works**: tokens are kept in the reader's NVS, and nobody pairs again unless the owner revoked the agent |
| Who can change the rule | nobody | nobody: a constant in the firmware | the owner, from the Ready menu on the reader. No MCP tool and no portal request can |

What an agent reads (**Established** on the simulator, `test/e2e/pbsim_e2e.sh` step 3b, which calls `initialize` over pinned HTTPS before and after the owner changes the setting). After the standing text about notes and permissions, with the default:

> This server stops by itself after 15 minutes without an authenticated request; the owner sets that time on the reader. When it no longer answers, ask the owner to open Pocket Brain on the reader again; your token still works then, unless the owner revoked it.

And with no automatic stop chosen:

> This server runs until the owner leaves the Pocket Brain screen on the reader. When it no longer answers, ask the owner to open Pocket Brain on the reader again; your token still works then, unless the owner revoked it.

For someone who sets an agent up:

- **An agent that works in long stretches with pauses** (a coding session that asks for a note now and then) will find the server gone after a pause of more than 15 minutes. Either the owner chooses a longer time on the reader, or the agent's user opens Pocket Brain again when asked.
- **A client that keeps a session open does not keep the server up**: only answered calls with a valid token do. A call every few minutes would, at the cost of the reader's battery; nothing in this project does that.
- **Nothing that was answered is lost when the server stops**: a write the server answered is on the card. The stop comes only after the whole quiet time, and a call being served counts as activity before the stop is looked at.
- **The browser is apart**: a signed-in browser's session ends after its own 15 quiet minutes whatever the setting says (D-042).
- **The sentence is read at `initialize`.** A client that connected before the owner changed the setting keeps the sentence it read; the stop itself follows the new setting at once.

**Not shown on a reader:** all of the above is the library's behaviour, tested on a computer; the firmware reads and writes the setting through code that was compiled and read, never run.

## 7. The artifact

```sh
PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6 /path/to/work   # from a clean commit; compiles and packs, never uploads
```

The folder `build/release/pocket-brain-x4pro-rc6/`, made here from commit `ba100ed` (**Established**, this session):

| File | Bytes | SHA-256 |
|---|---|---|
| `firmware.bin` | 5,846,832 | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| `firmware.elf` | 119,289,824 | `84125f9fb4124e51feea69ace3a965c2d3169938528bcb9eb79efe68c17245c7` |
| `build-info.json` | 1,099 | `4d3bd66197959cf85f723c023e3fb0b82dd0fecdc82ad0276298859d4397382b` |
| `pocket-brain-x4pro-rc6-source.tar.gz` | 87,607,075 | `96f4dae51b8167560400ca8bc971e8e91fdc12af7e560922fd1fe29ec626b52f` |
| `pocket-brain-firmware.json` | 1,634 | `e80011fe4d4957a69b71525337d542de48f78628a62f713e66eb421cf2335481` |
| `SHA256SUMS` | 436 | `cf9f3e12cf644d566828ef6ee51deb9b87c041088f2cb557280932349802e3bd` |

`firmware.bin` and `firmware.elf` depend on the firmware's sources and on the lock file only. The three other files name the Pocket Brain commit and change with every commit, also one that touches only a document: compare the image's digest, not the folder's.

The manifest `pocket-brain-firmware.json` (format `pocket-brain-firmware/1`, made by Pocket Hub's own code from the folder's files):

| Field | Value |
|---|---|
| `tag` / `version` / `channel` | `rc6` / `0.7.0` / `rc` |
| `image.file`, `image.bytes`, `image.offset` | `firmware.bin`, 5,846,832, `0x10000` |
| `image.sha256` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| `hardware` | board `xteink-x4pro`, chip `esp32s3`, flash 16,777,216 bytes, app offset `0x10000`, app at most 6,553,600 bytes |
| `install.method` | `app-only`; keeps bootloader, partition-table, nvs, otadata, littlefs |
| `upgrade_from` | `["rc5"]` |
| `provenance` | FreeInk SDK commit, build date `1797552000`, PlatformIO Core 6.2.0, `built_by: release.sh` |
| `pocket_brain_commit` / `crosspoint_commit` | `ba100ed…` / `ebccd997ba87…` |

How to check a folder, on any computer (**Established**: all three run here, all three passed):

```sh
cd build/release/pocket-brain-x4pro-rc6 && sha256sum -c SHA256SUMS
PYTHONPATH=hub python3 -m pocket_hub verify-release build/release/pocket-brain-x4pro-rc6
PYTHONPATH=hub python3 -m pocket_hub import-release --data-dir /a/scratch/folder build/release/pocket-brain-x4pro-rc6
```

**Reproducible.** The image depends on the sources and the lock file, not on the folder, the clock or the Pocket Brain commit (**Established** for the rows below):

| Build | Where | SHA-256 of `firmware.bin` |
|---|---|---|
| RC5 control build (Loop 022), unchanged sources | this computer, folder `base` | `38d2d568cac421d6e140cc3c55a5d5d3e9657d22d322688f6bca9a8b976cac26` |
| RC6 as Loop 022 built it, **replaced** | this computer, and CI twice in each of runs 50343724539 and 50347416652 (Loop 022) and 50365258027 (Loop 023) | `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07` |
| RC6, Loop 022a: trial build of the working tree | this computer, folder `rc6a-try` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| **RC6, Loop 022a: the release**, clean commit `ba100ed` | this computer, folder `rc6a-rel` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| RC6, Loop 022a: second build | this computer, folder `rc6a-b` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| RC6, Loop 022a: `release.sh rc6` in CI | GitHub Actions, run 50378504895, pull request merge commit `fcaba13`, `build/crosspoint` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |
| RC6, Loop 022a: the second build of the same CI job | GitHub Actions, same run, `build/crosspoint-b` | `c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2` |

**Two images have carried the tag `rc6`.** Loop 022 built `928d8908…70ac07` (5,842,992 bytes), CI built the same bytes twice in each of three runs (Loops 022 and 023), and Pocket Hub's Loop 023 verified that folder. This build replaces it, with the same tag and the same version `0.7.0`, because nothing was published or installed (D-051, assumed). Tell them apart by the image's SHA-256, or by `pocket_brain_commit` in the manifest. A Pocket Hub that kept the Loop 022 folder must import the new one to offer it.

**What the folder is not.** It holds no bootloader and no partition table: it is not a full-flash image and cannot restore a reader. Its image is for an X4 Pro that runs RC5. It is a workflow artifact and a local folder; **no GitHub Release exists** and none was drafted.

A build with `-DPB_PORTAL_TRASH=0` (a portal that cannot remove a note) was compiled in Loop 022, on that loop's sources: it compiled and fit (5,842,976 bytes, SHA-256 `1be87cdc…c88396`). It was not built again in Loop 022a. It has another digest and is not the release.

## 8. For Pocket Hub

The Hub stream wrote what it needs in [rc6-readiness.md](rc6-readiness.md) §7. Answer, item by item:

| Asked | Answer |
|---|---|
| A `firmware/release.sh rc6` folder from a clean commit, with `PB_RELEASE_UPGRADE_FROM=rc5` | **Done** (section 7). CI makes it on every pull request of this branch and uploads it as the artifact `pocket-brain-x4pro-rc6-<commit>` |
| The image under 6,553,600 bytes | **Done**: 5,846,832 |
| The portal's version string in the image's app description | **Not done, on purpose** (D-055). The bootloader reads that structure before it starts the application, and nothing here can be tried on a reader. The version is in the manifest; a running reader says `0.7.0` to a signed-in portal client (`firmware` in the session answer) and to a paired agent (`serverInfo.version`) |
| Nothing else: manifest, `SHA256SUMS`, provenance come from `release.sh` | **Unchanged**: `release.sh` is the Hub stream's file; only its default tag moved from `rc5` to `rc6` |

What the Hub stream should know, and decides for itself (no file under `hub/` was changed here, and its tests pass unchanged: 216 tests, 3 skipped):

- **Loop 023 (Hub stream, draft pull request #19) took the Loop 022 folder from CI**: verified, imported, and run through backup, install and a rollback rehearsal in simulation ([rc6-readiness.md](rc6-readiness.md) §8). Its documents name that image, `928d8908…70ac07`. **This build is another image**: same tag `rc6`, same version `0.7.0`, same manifest format, another digest (section 7). A Hub that kept the Loop 022 folder must import the new one to offer this build. The Hub's code pins no digest (`git grep 928d8908 -- hub` finds nothing): it reads the manifest of the folder it is given. Loop 023's documents and report are the Hub stream's and are left as written.
- **A reader does not say its tag, but its image says which build it is.** The firmware knows `0.7.0`, not `rc6`, and the description's version text is the same in every release. The description also holds the SHA-256 of the build's ELF file: 32 bytes at offset 176 of the image, inside the first 512 bytes Pocket Hub already reads. That digest is in each release's manifest and `SHA256SUMS` as the `firmware.elf` entry (**Established** on the RC5 control build, `3afbe0d2…`, and on RC6, `84125f9f…`). So the release on a reader can be told from the start of `app0` in a backup, with no change to the firmware. Pocket Hub does not read that field today; whether it should is the Hub stream's decision.
- **RC6 was never run on a reader.** A real install is still the four phases of D-063, each with the owner's go, and RC6's first start is itself a test (section 10).
- **The portal's API for the Hub is unchanged** from Loops 014 and 016 ([web-portal-api.md](web-portal-api.md)); the firmware serves the same routes as the simulator, from the same library.

## 9. What was checked

| Check | Result | What it showed |
|---|---|---|
| `firmware/scripts/check-patches.sh` | **passed** | Every patched file is on the allowed list (5 files). The texts patch was applied to pristine copies of CrossPoint's two files and made again from them: the same lines. |
| A trial build of the working tree, `firmware/build.sh` | **passed** | Exit 0, no warning, 5,846,832 bytes, SHA-256 `c1943c59…b9d5b2`: made before the commit, and the same bytes as the release build made after it. |
| `PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6` from the clean commit `ba100ed` | **passed** | Exit 0, 5,846,832 bytes under the 6,553,600 gate, SHA-256 `c1943c59…b9d5b2`; no warning in the log. The script's own `verify-release` step says « compatible with the X4 Pro ». |
| A second build in another fresh folder, `firmware/build.sh` | **passed** | Exit 0, no warning. `firmware.bin` and `firmware.elf` (`84125f9f…7245c7`) have the release build's digests. With the trial build that is three builds of the same sources in three folders, one image. |
| `sha256sum -c SHA256SUMS` in the release folder | **passed** | Five files of five. |
| Pocket Hub's checker on the folder, `verify-release` and `import-release` | **passed** | `verify-release` exits 0 and says « compatible with the X4 Pro » with this image's digest; `import-release` into a scratch data folder says « release rc6 verified and kept as a local build ». Run with the Hub's code as it is on this branch (0.8.0, Loop 023), which refuses a manifest with an unknown field. |
| The image read with a script | **passed** | The committed gzip page is in it once, at `0x131568`, and unpacks to `portal.html`. The 24-byte header and the description's text equal RC5's control build and the Loop 022 image; the description's ELF digest equals `sha256(firmware.elf)` and differs from Loop 022's. « Automatic stop », « Arrêt automatique », the key name `idle_min` and both sentences for agents are in it, and in neither earlier image; the Ready hint of Loop 022 is gone; `0.7.0` is in it and `0.6.0` is not. |
| Sections of the ELF files, `xtensa-esp32s3-elf-size -A` | **passed** | Against RC5: code +57,580 bytes, read-only data +50,512. Against Loop 022: code +2,700, read-only data +1,024, static RAM 0, code in RAM 0. |
| Third-party libraries of the builds, `ls .pio/libdeps/x4pro` compared | **passed** | The same 32 entries in RC5's control build and in this one: no third-party library added or removed. |
| `make test` (g++ 13, C++17, ASan and UBSan) | **passed** | 1,817 checks, 0 failures (test_core 55, test_mcp 215, test_memory 257, test_tls 49, test_ui 178, test_portal 911, test_hal_note_store 152); then 8, 19 and 12 tests of the Python tools and 18 Node tests of the page's logic (Node 20.20.2 here). Loop 022 had 1,749 checks: test_portal gained 62, test_mcp 6. New here: `test_idle_stop_setting`, the session test with no automatic stop, the timer attached to every contract replay, and `test_server_instructions`. |
| The new tests checked by breaking the code on purpose | **passed** | 10 faults of 10 make a test fail or stop the build: the default becomes 30 minutes; a stored value that is not offered (45) is accepted; a stored value is cut to 16 bits before it is compared; « none » counts as time run out; a change of the setting is not applied; a change of the setting forgets the quiet time already counted; the sentence for agents says « runs until » when the time is 15 minutes; the sentence drops what to do when the server no longer answers; the screen's label no longer shows hours; the server ignores the completed instructions. The unchanged copy passes. One fault could not be applied at the first run, because `make format` had moved the line it looked for; it was written again and run alone. |
| `make e2e` | **passed** | « E2E PASS » (14 steps; the new step 3b calls `initialize` over pinned HTTPS and reads the sentence for 15 minutes, 2 hours, a value that is not offered and none) and « PORTAL E2E PASS » (20 steps, unchanged). |
| `make lint`, `make tidy`, `make format-check`, `make scan` | **passed** | All four exit 0: strict compile with no warning, clang-tidy on 33 files with no finding, formatting as clang-format 19 writes it, and the public-safety scan (463 files clean, on the tree with this loop's documents). |
| `make portal-page-firmware` and `make portal-page` | **passed** | Headless Chromium: 90 checks with the page as the firmware carries it, 89 with the page from its source file, 0 failures. The page did not change in this loop. Firefox, Safari and a phone were not tried. |
| `make site` | **passed** | Exit 0, 94 files; the new devlog page is in it. |
| Pocket Hub's own tests, `make hub-test` | **passed** | `make hub-test` on this branch's tree: 216 tests pass, 3 skipped; `git diff` on `hub/` against the Hub stream's head (`8a59d78`) is empty. |
| The automatic stop tried on the simulator as the development guide says | **passed** | The simulator, started with the documented command, says « automatic stop: 15 min ». An agent paired with `tools/pb-pair.sh` reads the 15-minute sentence at `initialize`; after `idle 60` it reads 60 minutes; after `idle 0`, the « runs until » sentence; `idle 45`, which is not offered, gives 15 minutes. The token is not in the simulator's log. The trial agent was revoked at the end. |
| GitHub Actions on the pull request | **passed** | Run 50378504895 on `af6488e` (pull request merge commit `fcaba13`): six jobs green. The firmware job built RC6 twice on GitHub's runner, in two folders: both builds give 5,846,832 bytes and the image this computer gives, `c1943c59…b9d5b2`, and the release folder's `firmware.elf` has the digest this computer gives; its `verify-release` step says « compatible with the X4 Pro ». Host job: 1,817 checks, 18 Node tests with Node 22.23.5, both end-to-end scripts. Three attempts were needed, for reasons outside the code: at the first, the two Pocket Hub jobs and the firmware job failed at checkout (the runner could not reach github.com at 20:08 UTC); at the second, the Windows job hung for 29 minutes while installing Node and was cancelled; at the third it passed. No file changed between the attempts. |
| The firmware's own wiring of the setting | **not_run** | Compiled for the reader with no warning, and read. No test on a computer: `PocketBrainService` and `PocketBrainActivity` need the reader's NVS, HTTPS server and panel. The rule they call is the library's, which is tested, and the simulator runs the same calls in the same order. |
| A real MCP client program | **not_run** | `curl` made the `initialize` calls, as in the end-to-end script. No agent program was connected, so how a given client shows `instructions` to its model was not seen. |
| Anything on a reader | **not_run** | Forbidden in this mission. RC6 never started on a reader; section 10 of docs/rc6-firmware.md lists what only a reader can show. |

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
9. **The idle stop**: with nothing chosen, 15 quiet minutes, then the screen closes; that a busy agent keeps the server up and a quiet one does not. Then the setting: that « Automatic stop », its list and the Ready screen's line fit the panel in English and French, that a choice holds after the screen is closed and opened again, that « none » behaves as RC5 does, and what an agent reads in `instructions`.
10. **A way back**: a verified backup before the write, and RC5's image at hand (D-063).
