# Pre-flash readiness for the X4 Pro (Loop 006)

> Loop 006 · Last reviewed: 2026-12-16
> **Nothing was written to the device, and no COM port was opened.** Every finding below comes from reading files on disk (the owner's backups, the RC1 folder), from Windows' device database or from source code. Claims are marked **Established** (seen in this loop), **Hypothesis** (likely, not proven) or **Owner** (only the owner can confirm). Backup hashes are deliberately not written here.

## Verdict

| Step | Verdict | Why |
|---|---|---|
| Gate 0 · read-only esptool check | **NO-GO until esptool is installed on Windows** | esptool is not installed on Windows; it has never talked to this device from Windows |
| Gate 1 · restore test (a write) | **NO-GO** | Needs gate 0 done, an off-disk copy of the backup and the owner's separate authorisation |
| Gate 2 · RC1 install (a write) | **NO-GO** | Needs gate 1 done and its own authorisation |

The software side is ready. RC1 passes every offline compatibility check against the stock bootloader and partition table, with one warning: ESP-IDF 6.1 bootloader, ESP-IDF 5.5 app (§4). What remains is on the owner's side, and none of it is a technical blocker.

```mermaid
---
title: Gates before the first write (scope: X4 Pro, Loop 006 state) · Last reviewed: 2026-12-16
---
flowchart TD
  P["Owner: esptool 5.3.0 on Windows, backup copied off this disk, folder access restricted"] --> G0{"Authorisation 0: read-only check"}
  G0 --> R0["flash-id, then verify-flash of x4-third.bin against the device"]
  R0 --> M{"Device equals x4-third.bin?"}
  M -- "yes" --> G1{"Authorisation 1: restore test"}
  M -- "differs only in nvs or littlefs" --> RB["Owner reads a fresh backup, then repeat gate 0"]
  M -- "differs elsewhere or no connection" --> S["Stop and report"]
  G1 --> W1["Write x4-third.bin at 0x0, verify, boot the stock reader"]
  W1 --> G2{"Authorisation 2: install RC1"}
  G2 --> W2["Write firmware.bin at 0x10000, verify, first-run checks"]
```

*Each diamond is an owner decision or a check result; nothing moves to the right without it. Gate 0 reads only, but esptool still resets the chip into download mode, so it needs its own authorisation (CLAUDE.md hard rules).*

## 1. The three backups

| File | Size | Equal to | Read |
|---|---|---|---|
| `x4-original.bin` | 16 777 216 B | — | 2026-12-15 19:21 (file time) |
| `x4-second.bin` | 16 777 216 B | `x4-third.bin` byte for byte | 2026-12-16 08:33 |
| `x4-third.bin` | 16 777 216 B | `x4-second.bin` byte for byte | 2026-12-16 08:45 |

**Established:** the SHA-256 values the owner reported match the files, computed again in this loop. They are kept out of this repository.

### What differs between the original and the second read

`tools/flashimg/flashimg.py diff` attributes each of the 7 differing 4 KiB blocks to a partition, using the dump's own partition table:

| Block | Partition | Bytes changed | What changed (from the dumps' content) |
|---|---|---|---|
| 0x00B000 | `nvs` (0x9000–0xE000), active page 3 of 5 | 113 | Two items rewritten: `fw/boot_last` and `nvs.net80211/sta.pwr_reset`. NVS never edits in place: it marks the old entry erased and appends a new one, which is why the page changed. |
| 0xFD2000, 0xFD3000 | `littlefs` (0xFD0000–0xFE4000) | 3 380 each | Erased in the original, written in the second. 3 380 B is exactly the size of the stock Wi-Fi known-networks file, rewritten copy-on-write into fresh blocks. |
| 0xFD5000, 0xFD6000, 0xFDB000, 0xFDC000 | `littlefs` | 421 to 2 680 | Metadata and data of the two rewritten files. |

File-level comparison (names and sizes only, read with `littlefs-python`): the same 4 files and sizes are in both reads. Two of them have new content: the Wi-Fi known-networks list and a reading "desk" digest. The Bluetooth bonds file and the last Wi-Fi file are unchanged.

**Established, identical in all three reads:** the bootloader, the partition table (MD5 valid), otadata (one entry: seq 1, VALID → app0), app0 (the vendor reader), app1 (erased) and coredump (erased).

**Hypothesis:** the stock firmware ran between the first and the second read. It records its last boot (`boot_last`) and refreshed its Wi-Fi state. The two reads twelve minutes apart are identical, so reading does not change the flash, and the stock app did not write between them. How the device was used between the reads is **Owner** knowledge.

**Consequence.** The flash does change whenever the stock reader runs, but only in `nvs` and `littlefs`. Restoring an older backup would bring back older Wi-Fi and reading state; it would not affect the bootloader or the app. Proposed D-026: restore from `x4-third.bin`.

### Privacy of the backups

**Established:** the dumps hold the stock firmware's Wi-Fi station data (`nvs.net80211`, the Wi-Fi files) and Bluetooth bond keys (`nimble_bond`, the bonds file). `C:\Backup` grants read access to `BUILTIN\Users` and modify access to `Authenticated Users`, the default for a folder made at the root of `C:`. Any other local account can read them. Restricting that folder is the owner's call (§6); this loop changed no permission.

## 2. Inventory (read-only, 2026-12-16)

| Item | Seen | How |
|---|---|---|
| WSL Python | 3.12.3 | `python3 --version` |
| esptool in WSL | 5.3.0, inside PlatformIO's environment only | `~/.platformio/penv` |
| Serial device in WSL | None (`/dev/ttyACM*` absent) | `ls /dev` |
| Windows PowerShell | 5.1 | `powershell.exe` from WSL |
| Windows Python | 3.13.14 (Microsoft Store build), pip 25.3; `py` launcher absent | `python --version` |
| esptool on Windows | **Not installed** (neither module nor command) | `importlib` check |
| X4 Pro | **Plugged in**, `USB Serial Device (COM7)`, VID:PID 303A:1001, status OK | PnP database; the port was not opened |
| usbipd-win | Installed; device **Shared**, not attached (Windows owns COM7) | `usbipd list` |
| RC1 folder | `build/release/pocket-brain-x4pro-rc1/` (git-ignored), downloaded from CI | §3 |

`tools/windows-preflash-check.ps1` repeats this whole inventory in one read-only command (§7).

## 3. Release candidate 1

**Established:**
- Downloaded from CI run 49720762629: commit e3c7bfb, all four jobs green. The artifact expires on 2027-01-15.
- `sha256sum -c SHA256SUMS` passes for all four files.
- `firmware.bin` is 5 620 608 B, with SHA-256 `9f57780f…` as in [release-candidate.md](release-candidate.md).
- `build-info.json` records a clean tree, CrossPoint ebccd997, `uploaded: false`.

Offline compatibility check, `flashimg.py check-app x4-third.bin firmware.bin`:

| Check | Stock | RC1 | Result |
|---|---|---|---|
| Chip | ESP32-S3 (bootloader) | ESP32-S3 | PASS |
| Flash mode / size / speed in header | DIO / 16 MB / 80 MHz | DIO / 16 MB / 80 MHz | PASS |
| Boot slot | otadata → app0 @0x10000 | written at 0x10000 | PASS |
| Fits the slot | app0 is 8 257 536 B | 5 620 608 B (68 %) | PASS; no overlap with any partition |
| Chip revision | v0.2 | accepts 0 to 65535 | PASS |
| eFuse block revision | 0..199 | 0..199 | PASS |
| MMU page size | 64 KB | 64 KB | PASS |
| Secure version (anti-rollback) | 0 | 0 | PASS |
| ESP-IDF | bootloader v6.1 | app v5.5.5 | **WARN** (§4) |

## 4. Flash risks at 0x10000, bootloader and partitions

| Risk | Evidence | Status |
|---|---|---|
| The ESP-IDF 6.1 bootloader does not start an ESP-IDF 5.5 app | Headers and descriptors are compatible (§3). CrossPoint's README documents this very install (app at 0x10000) for the X4 Pro. Nobody here has seen it boot on this unit. | **Hypothesis: it boots.** If not, gate 1's write is the rollback. |
| CrossPoint's own partition table differs from the stock one: its app1 is at 0x650000 and it has a 3.4 MB `spiffs` partition | The app reads the table on the flash, which is the stock one: app1 at 0x7F0000, no `spiffs`. CrossPoint's flash font cache finds no SPIFFS partition and turns itself off (`FlashBlobCache::open` returns false). Its OTA and SD updates use `esp_ota_get_next_update_partition`, so they would go to the stock app1. | **Established** from code; runtime **not seen** |
| Stock data overwritten | RC1 writes only 0x10000–0x56C37F. CrossPoint sets `WiFi.persistent(false)`, so the Wi-Fi driver does not rewrite `nvs.net80211`. CrossPoint and Pocket Brain add their own NVS namespaces; the stock littlefs (subtype 0x83) is never looked up. | **Established** from code |
| A CrossPoint OTA or SD update is run later | It writes the stock app1 and switches otadata. The rollback still covers it, because it rewrites the whole flash. | Owner: avoid until RC1 is accepted |
| No route back if USB stops answering | The ROM download mode cannot be erased. Secure Boot and flash encryption are off (Loop 001). USB download works over the built-in USB-Serial/JTAG: three full reads went through it. GPIO0 is the Left button; holding it at power-on should enter download mode. | Download over USB **established**; the button route is a **hypothesis** (never tried) |
| Power or cable lost while the restore writes the bootloader sector | The chip would be left without a bootloader, but the ROM download mode would still let the write be repeated. | Remaining risk, low; keep the device on USB and charged |
| esptool on Windows does not reach the device | The backups were made with Web Serial in a browser. esptool through usbipd failed twice in Loop 002. esptool on Windows has never been tried. | **Unknown**: gate 0 answers it without writing |

## 5. Decisions D-015 to D-025, reviewed

| Decision | Still holds? | Note |
|---|---|---|
| D-015 Firmware = pinned CrossPoint + patches + overlay | Yes | CI builds it on every push |
| D-016 App-only write at 0x10000 | Yes, strengthened | `check-app` passes. Its "5.4 MB" now reads 5.6 MB (5 620 608 B); corrected in DECISIONS.md. |
| D-017 BM25 lexical search on the device | Yes | Its limits now work together with D-024 |
| D-018 Agent server ships with TLS | Yes | — |
| D-019 `esp_https_server` and mbedTLS | Yes | Runtime heap still unmeasured (first run) |
| D-020 SPKI pin in the QR code | Yes | — |
| D-021 Secrets in NVS `pocketbrain` | Yes | The restore erases them (rollback note in [flash-procedure.md](flash-procedure.md)) |
| D-022 Authentication back-off | Yes | — |
| D-023 Reproducible firmware | Yes | Confirmed again: the e3c7bfb artifact equals the documented hashes |
| D-024 Index memory budget | Yes | — |
| D-025 Restore test before RC1 | Yes, refined | D-026: restore from `x4-third.bin`, and gate 0 (read-only) comes first |

All of them are still **proposed**: only the owner confirms decisions.

## 6. GO/NO-GO checklist

| # | Item | Status | Who |
|---|---|---|---|
| 1 | ESP32-S3, 16 MB flash, 8 MB PSRAM; Secure Boot and flash encryption off | **Done** (Loop 001) | — |
| 2 | Two full reads with the same SHA-256 | **Done**: `x4-second` = `x4-third` | Owner |
| 3 | Differences with the first read explained | **Done** (§1): only `nvs` and `littlefs` | Agent |
| 4 | A copy of `x4-third.bin` on another disk or a USB key | **Open**: the three files are on the same disk | Owner |
| 5 | `C:\Backup` closed to other local accounts | **Open** (recommended, not blocking) | Owner |
| 6 | esptool 5.3.0 installed on Windows | **Open** | Owner |
| 7 | Device port known | **Done**: COM7 (303A:1001), shared but not attached to WSL | — |
| 8 | RC1 present, hashes OK, CI green, offline compatibility PASS | **Done** (§3) | Agent |
| 9 | Flash and rollback procedure, with gate 0 | **Done** ([flash-procedure.md](flash-procedure.md)) | Agent |
| 10 | Decisions D-015 to D-026 confirmed | **Open** | Owner |
| 11 | Gate 0, the read-only check: `flash-id` and `verify-flash` of `x4-third.bin` | **Open**, needs authorisation 0 | Owner + agent |
| 12 | Device charged above 50 %, on USB, no other program on COM7 | At the time of the step | Owner |

**GO for gate 0** once items 6 and 12 are done, and the owner authorises it.
**GO for gate 1** once items 4, 10 and 11 are done, with a separate authorisation.
**GO for gate 2** only after gate 1 has worked, with its own authorisation.

## 7. One-line diagnostic (Windows, read-only)

From the repository folder in PowerShell:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\windows-preflash-check.ps1 -BackupDir C:\Backup
```

It reports Python, esptool, the COM port, the usbipd state, the backup sizes and hashes (private), whether the backup folder is open to other accounts, and the RC1 hash check. It opens no port and needs no administrator rights.

Offline dump tools, from WSL or Windows: `python3 -I tools/flashimg/flashimg.py inspect|diff|check-app …`. They never print NVS values or file contents.
