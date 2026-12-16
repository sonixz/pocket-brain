# Release candidate 1 for the Xteink X4 Pro

> Loop 005 · Last reviewed: 2026-12-16
> One page for the owner: what RC1 is, what is still missing before a first upload, and what an authorisation would cover. **RC1 has never been uploaded or run on a device.**

## 1. What RC1 is

RC1 is the CrossPoint Reader firmware with Pocket Brain added. It is built from:

- CrossPoint `ebccd99` and the FreeInk SDK `f588436`;
- three Pocket Brain patches;
- the Pocket Brain screen and libraries, from the Pocket Brain commit recorded in `build-info.json`.

Release commit: `0511e96`. Later documentation-only commits give the same `firmware.bin`; their `build-info.json` and source bundle name the newer commit, so those two hashes change. Everything CrossPoint does stays: reading, buttons, EPUB, Wi-Fi, file transfer. A new **File Transfer → Pocket Brain** screen adds the rest:

- it indexes the Markdown notes on the microSD;
- it serves them to coding agents over HTTPS on the local network;
- it pairs each agent with a code and a QR code, after the owner approves it on the device;
- it lists the paired agents and revokes them.

| File (folder `pocket-brain-x4pro-rc1/`) | What it is |
|---|---|
| `firmware.bin` | **The only file meant for the device**, written at 0x10000 |
| `firmware.elf` | The same build with symbols, for debugging |
| `build-info.json` | Commits, tool versions, size, hash, install offset |
| `pocket-brain-x4pro-rc1-source.tar.gz` | The GPLv3 corresponding source (Pocket Brain, CrossPoint, FreeInk SDK, the libraries as compiled), with rebuild steps |
| `SHA256SUMS` | `sha256sum -c SHA256SUMS` checks the four files |

```
9f57780ff6d7b35c163caea0e300c4b4e346555127312a49ccc4a0bb714c382e  firmware.bin
4e1c422dbdce0a087d39ee8775be1c4d1cf6a58de1465374d7f84563ff50142d  firmware.elf
e9358775e0e7888d6a1ce5f60a3c4e7262a4a8210a6c1262d4ec7bb55e2421c5  build-info.json
2ef3751d85bb2ef9280807392f9d55d607fbfea7638dcb0a08214803068a62b3  pocket-brain-x4pro-rc1-source.tar.gz
```

| Fact | Value | Status |
|---|---|---|
| `firmware.bin` SHA-256 | `9f57780ff6d7b35c163caea0e300c4b4e346555127312a49ccc4a0bb714c382e` | Established: local build and CI give the same bytes |
| `firmware.bin` size | 5 620 608 bytes; app slot limit 6 553 600 | Established |
| Static RAM, flash used | 114 196 of 327 680 bytes; 5 615 346 bytes of flash | Established (RC1 build) |
| Reproducible | Same bytes from two work directories and two machines. All four release files are identical locally and on CI for commit `0511e96` | Established; CI checks two builds on every push |
| Where to get it | `firmware/release.sh rc1` locally, or the CI workflow artifact `pocket-brain-x4pro-rc1-<commit>` (30 days). No GitHub Release | Established |
| Licence | Combined image GPLv3 (wolfSSL inside); Pocket Brain sources MIT | Established |

## 2. Known limits

| Limit | Effect | Status |
|---|---|---|
| Never run on hardware | Every screen, the TLS handshake, the heap and timings are unverified | Established |
| CrossPoint (ESP-IDF 5.5) under the vendor's ESP-IDF 6.1 bootloader | CrossPoint documents this install for the X4 Pro; not seen working here | Hypothesis |
| TLS heap | mbedTLS uses internal RAM only (`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`); about 40–50 KB per handshake, 2 sockets at most | Hypothesis, measure on first run |
| Index budget | At most 250 000 postings (about 2 MB). That is about 1 000 notes of 150 words or 900 notes of 300 words. Beyond that, notes are left out and the screen shows `+` | Established (pbbench, unit test) |
| Index speed | 1 000 notes in 50–85 ms on the PC; the ESP32-S3 is much slower, and reading the microSD adds more | Device time unknown |
| Device secrets | TLS key and token hashes in NVS, in clear (no flash encryption, D-007). Someone holding the device can read them | Established, accepted |
| Agent trust | Agents pin the device key (QR code). If NVS is erased, the device makes a new key and every agent must pair again | Established |
| One app slot | RC1 replaces the vendor app in app0. The way back is the full backup | Established |
| Static analysis | clang-tidy covers Pocket Brain's host-buildable code. The firmware-only files (`PocketBrainService`, `PocketBrainActivity`, `HalNoteStore`) are only compiled with CrossPoint's warnings | Established |
| LGPL parts (Arduino core, WebSockets) | `firmware.elf` and the source bundle are provided; relinking was not tried | Hypothesis: sufficient |

## 3. Pre-flash checklist

| # | Item | Status | Who |
|---|---|---|---|
| 1 | Device inventory: ESP32-S3, 16 MB flash, 8 MB PSRAM, Secure Boot and flash encryption off | **Done** (Loop 001, authorised read) | — |
| 2 | First full 16 MB backup | **Done** (owner, CrossPoint web tool) | Owner |
| 3 | Backup layout read offline: partitions, bootloader, NVS, littlefs | **Done** ([x4pro-flash-map.md](x4pro-flash-map.md)) | Agent |
| 4 | Second full read with the same SHA-256 as the first | **Done** (Loop 006): `x4-second` = `x4-third`; the first read's differences explained | Owner |
| 5 | A copy of the restore image on another disk | **Done** (owner, 2026-12-16): `x4-fourth.bin`, D-027 | Owner |
| 6 | Restore test: the backup written back, verified, device works as before | **Missing**, needs authorisation 1 | Owner + agent |
| 7 | RC1 built, reproducible, hashes recorded, source bundle | **Done** (this loop) | Agent |
| 8 | Flash and rollback procedure written with exact commands | **Done** ([flash-procedure.md](flash-procedure.md)), never executed | Agent |
| 9 | Host tests, e2e over pinned HTTPS, static analysis, scans, CI green | **Done** | Agent |
| 10 | Owner confirms decisions D-015 to D-026 | **Missing** | Owner |
| 11 | esptool 5.3.0 installed on Windows; COM port of the X4 Pro known | Port **known** (COM7); esptool **missing** | Owner |
| 12 | Device charged above 50 %, on USB | At the time of writing | Owner |

**The checklist is not complete.** Items 5, 6, 10 and 11 belong to the owner. Loop 006 added a read-only gate 0 before item 6, and turned this list into GO/NO-GO gates in [pre-flash-readiness.md](pre-flash-readiness.md) §6. Until they are done, no write to the device is proposed.

## 4. What an authorisation would cover

There are two separate authorisations, in this order. Each covers only what it names.

1. **Restore test.** On the X4 Pro, attached to WSL as `/dev/ttyACM0` (D-027):
   - write the owner's backup file back over the whole 16 MB flash at offset 0x0;
   - run `verify-flash`.

   Nothing else: no eFuse, no erase command, no other file.
2. **Install RC1.** Only after the restore test has worked:
   - write `firmware.bin` (SHA-256 above) at offset 0x10000;
   - run `verify-flash`;
   - then start the device and do the first-run checks of [flash-procedure.md](flash-procedure.md) §5.

The rollback is the write of authorisation 1, repeated.
