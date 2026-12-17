# Pre-flash readiness for the X4 Pro (Loops 006 and 007)

> Loop 006, updated by the Loop 007 hardware preflight (§8) · Last reviewed: 2026-12-16
> **Nothing was written to the device, and no serial port was opened, in either loop.** Every finding below comes from reading files on disk (the owner's backups, the RC1 folder), from Windows' device database or from source code. Claims are marked **Established** (seen in this loop), **Hypothesis** (likely, not proven) or **Owner** (only the owner can confirm). Backup hashes are deliberately not written here.

## Verdict

| Step | Verdict | Why |
|---|---|---|
| Gate 0 · read-only esptool check | **NO-GO: stopped before the first device command (Loop 007, §8)** | Every esptool connection reads eFuse registers, which the Loop 007 mandate excludes; the owner must decide |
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
| esptool does not reach the device | esptool through usbipd failed twice in Loop 002. | **Resolved** (Loop 007a): esptool 5.3.0 in WSL, attached by usbipd, ran `flash-id` and `verify-flash`; the procedure uses it (D-027) |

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
| 4 | A copy of the restore image on another disk or a USB key | **Done** (owner, 2026-12-16): the four backups are copied elsewhere | Owner |
| 5 | `C:\Backup` closed to other local accounts | **Open** (recommended, not blocking) | Owner |
| 6 | esptool 5.3.0 available | **Done in WSL** (PlatformIO, reaches the attached device); not installed on Windows | — |
| 7 | Device port known | **Done**: in Loop 007 the device is attached to WSL as `/dev/ttyACM0` (303A:1001); on Windows it was COM7 | — |
| 8 | RC1 present, hashes OK, CI green, offline compatibility PASS | **Done** (§3) | Agent |
| 9 | Flash and rollback procedure, with gate 0 | **Done** ([flash-procedure.md](flash-procedure.md)) | Agent |
| 10 | Decisions D-015 to D-026 confirmed | **Open** (D-027 accepted) | Owner |
| 11 | Gate 0, the read-only check: `flash-id`, then `verify-flash` of the restore image | **Done** (§9): `flash-id` passed; `x4-fourth.bin` matches the device in all six system regions (D-027) | Owner + agent |
| 12 | Device charged above 50 %, on USB, no other program on COM7 | At the time of the step | Owner |

**GO for gate 0** once items 6 and 12 are done, and the owner authorises it.
**GO for gate 1** once items 4, 10 and 11 are done, with a separate authorisation.
**GO for gate 2** only after gate 1 has worked, with its own authorisation.

## 7. One-line diagnostic (Windows, read-only)

From the repository folder in PowerShell:

```powershell
powershell -NoProfile -File tools\windows-preflash-check.ps1 -BackupDir C:\Backup
```

It reports Python, esptool, the COM port, the usbipd state, the backup sizes and hashes (private), whether the backup folder is open to other accounts, and the RC1 hash check. It opens no port and needs no administrator rights.

Offline dump tools, from WSL or Windows: `python3 -I tools/flashimg/flashimg.py inspect|diff|check-app …`. They never print NVS values or file contents.

## 8. Loop 007 hardware preflight (2026-12-16)

The owner authorised a read-only preflight: « J'autorise la Loop 007 Hardware Preflight, exclusivement en lecture seule … Aucun flash ni changement privilégié. » The same mandate excludes « eFuse (tout accès eFuse exclus) » and asks to stop on any unmet precondition.

### Launch parameters

| Parameter | Requested | Applied | Evidence |
|---|---|---|---|
| remote | yes | yes | Agent Manager `session_status`: applied, connection "unverified" (claude.ai visibility cannot be seen from Agent Manager); `git ls-remote origin` answers |
| brain | yes | yes | Agent Manager: "verified", the Brain answered this session's calls |
| document | yes | yes | Agent Manager: "verified", 25 proposals, 25 applied |
| loop0 | yes | yes | Agent Manager: applied, "unverified" from its side; this session called `loop0_guide`, `validate_report` and `render_mission` successfully |

### What changed since Loop 006 (established)

- The X4 Pro is now **attached to WSL** by usbipd (it shows `Attached`; this session did not attach it). Windows no longer lists COM7. WSL shows `/dev/ttyACM0` (303A:1001, group `dialout`, which this user belongs to). No process holds the port.
- esptool is still **not installed on Windows**. The existing esptool 5.3.0 in WSL (inside PlatformIO) can reach the attached device without any USB/IP change, so no Windows install was prepared.
- `x4-second.bin` and `x4-third.bin` are still identical (hash comparison and `flashimg diff`); hashes stay private. No independent copy was found on another drive: the PC has only drive C:, and no other 16 MiB `x4-*.bin` was found in Documents, Desktop, Downloads or OneDrive (three levels deep).
- `C:\Backup` access is unchanged: inherited read for `BUILTIN\Users`, modify for `Authenticated Users`. Nothing was changed.
- RC1: `SHA256SUMS` passes for the four files; `check-app` gives PASS with the same single warning.
- PowerShell's policy for this user is `RemoteSigned`. A script run from a `\\wsl.localhost` path is blocked; run from the repository on `C:` it is allowed. The commands in this page no longer use `-ExecutionPolicy Bypass`.

### Why no device command ran

The esptool 5.3.0 source was reviewed before running anything (`esptool/__init__.py` lines 566–572, `cmds.py` `flash_id` and `verify_flash`):

- **On every connection**, before any command, esptool prints the chip type, features, crystal and MAC. All of them are read from **eFuse registers** (read-only register reads, never a write).
- `flash-id` also reads the "flash type set in eFuse" field.
- `verify-flash` compares an MD5 digest computed on the chip; it reads raw flash only with `--diff`, which would not be used.

So no esptool command can avoid an eFuse register read, and the mandate excludes any eFuse access. The preflight stopped there. **Not run:** `flash-id`, `verify-flash`.

### Preflight verdict

**NO-GO for now**, for one reason only: the eFuse exclusion. Everything else needed for gate 0 is in place: device attached and reachable as `/dev/ttyACM0` without any change, esptool 5.3.0 present, backups stable, RC1 verified, options reviewed.

What would make it GO: the owner says whether esptool's **read-only** eFuse register reads during connection are allowed. If yes, gate 0 would run exactly these two commands, from WSL, with any MAC redacted from the output:

```bash
PY=~/.platformio/penv/bin/python   # esptool 5.3.0, already installed
$PY -m esptool --chip esp32s3 --port /dev/ttyACM0 --before default-reset --after no-reset-stub flash-id
$PY -m esptool --chip esp32s3 --port /dev/ttyACM0 --before default-reset --after hard-reset \
    verify-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 /mnt/c/Backup/x4-third.bin
```

- `--before default-reset` resets the chip into download mode over the USB-Serial/JTAG link. That is the same path the backups and the Loop 002 security query used; no button is needed.
- `--after hard-reset` restarts the stock reader at the end. The stock reader may then rewrite `nvs` and `littlefs`, as it did between the first and second backups.
- Through usbipd, long transfers failed twice in Loop 002. These two commands exchange little data: the 16 MB digest is computed on the chip.

### Recommendation for the first flash (separate from the preflight)

**Not recommended yet.** It stays an owner decision, after:

1. gate 0 passed (above);
2. a copy of `x4-third.bin` on another disk (none found);
3. decisions D-015 to D-026 confirmed by the owner; they are still **proposed**;
4. a separate authorisation for gate 1, the restore test, then another for gate 2, RC1.

Whether the stock ESP-IDF 6.1 bootloader starts the ESP-IDF 5.5 app remains a hypothesis until gate 2.

## 9. Loop 007a: eFuse reads allowed, device absent (2026-12-16)

The owner allowed « uniquement la lecture des registres eFuse nécessaire aux commandes flash-id et verify-flash dans WSL ». Before running anything, the installed esptool 5.3.0 was reviewed for everything these two commands do, including what they do implicitly.

| Step | What esptool does | Writes? |
|---|---|---|
| Reset into download mode (`--before default-reset`) | DTR/RTS sequence on the USB-Serial/JTAG link | No flash or eFuse write |
| Connect and print chip info | Reads eFuse registers: chip revision, features, MAC (`__init__.py` 566–572) | Read-only (now authorised) |
| `_post_connect` → `disable_watchdogs` | Writes RTC watchdog registers so the chip is not reset mid-command | Volatile registers, cleared by the next power-on reset; not flash, not eFuse |
| Stub upload (`run_stub`) | Loads the flasher stub into **RAM** | RAM only |
| `attach_flash` → `flash_spi_attach`, `flash_set_parameters` | Tells the ROM about the SPI flash; parameters kept in ROM RAM | RAM only; no flash or status-register write |
| `flash-id` | SPI `RDID` (0x9F) command, plus the "flash type" eFuse field read | Read-only |
| `verify-flash` without `--diff` | The stub computes an MD5 of the flash region and returns only the digest; `--flash-* keep` leaves the image untouched | Read-only; no raw flash data returned |
| `--after hard-reset` | Clears the RTC "force download boot" bit, then an RTS reset | Volatile register |
| `--after no-reset-stub` (first command) | Leaves the stub running and sends nothing. Plain `--after no-reset` would send a zero-length `FLASH_BEGIN` to leave the stub (`soft_reset`): it erases nothing, but it is avoided. | None |

No call in these paths sends an erase or program command to the flash, writes the flash status register (`write_status`, only reached by `write-flash-status`), or programs an eFuse (`espefuse` is a separate tool and is never invoked). **The two commands are safe as written in §8.**

**Prerequisite not met: the device is no longer connected.**
- At the start of Loop 007a, `/dev/ttyACM0` was gone.
- `usbipd list` shows no `303a:1001` device; only its persisted share entry remains.
- Windows lists no present VID 303A device.

The X4 Pro was unplugged or went to sleep, and its USB-Serial/JTAG link disappeared with it. Plugging it in, waking it and attaching it again to WSL are manual and USB/IP actions, outside this loop's authorisation. **No device command ran.**

**Still open, unchanged:**
- no independent copy of the backup on another disk;
- `C:\Backup` readable by other local accounts.

**Verdict, unchanged:** preflight NO-GO. The only remaining blocker for gate 0 is a connected and attached device; the authorisation and the command review are done.

### Update: device reconnected by the owner, gate 0 run (2026-12-16, 10:12)

The owner plugged the X4 Pro back in. It came back attached to WSL as `/dev/ttyACM0`, with the port free. Both commands of §8 ran as written, MAC redacted:

| Command | Result | Redacted evidence |
|---|---|---|
| `flash-id` | **Passed** | ESP32-S3 (QFN56) rev v0.2; Wi-Fi, BT 5 LE, dual core, embedded PSRAM 8 MB; crystal 40 MHz; USB-Serial/JTAG. Flash manufacturer 0x0b, device 0x4018, **16 MB**, quad, 3.3 V. Left in the stub. |
| `verify-flash 0x0 x4-third.bin` (16 MiB, digest only) | **Failed: digest mismatch** | `Verification failed (digest mismatch).` No raw data was read: `--diff` was not used. Then `Hard resetting via RTS pin`. |

**What the mismatch means.** The flash on the device today is not byte-for-byte `x4-third.bin`. One 16 MB digest cannot say where it differs.
- **Hypothesis:** the stock reader ran since 08:45 and rewrote `nvs` and `littlefs`, as it did between the first and second backups.
- **Not established:** that the bootloader, partition table and apps are still intact.

Per D-026, nothing is ever written over a mismatch.

**After the hard reset, the device disappeared from USB again**, on both Windows and WSL.
- **Hypothesis:** the stock firmware does not keep the USB-Serial/JTAG link up once it runs or sleeps. The port only exists for a while after plugging in or waking.
- So the per-region check below did not run. It is the same `verify-flash` command, digest only, on the non-secret regions: bootloader, partition table, otadata, app0, app1 and coredump.

**Next gate 0 run (proposed, same authorisation scope):**
1. The owner plugs in or wakes the X4 Pro until `/dev/ttyACM0` appears.
2. Run one `verify-flash` with the six region files cut from `x4-third.bin` at their offsets, with `--after no-reset-stub` so the link stays up.
3. Then the owner power-cycles the device.

If all six regions match, the mismatch is confined to `nvs` and `littlefs`. In that case, D-026 asks for a fresh full backup, read by the owner, before any restore test.

**Preflight verdict: NO-GO.**
- **Established:** connection, chip, 16 MB flash and esptool access work.
- **Not established:** the device's current content matches the stable backup.

### Update: per-region digest check (2026-12-16, 10:16, owner's go)

One `verify-flash` (digest only, `--after no-reset-stub`), against six region files cut from `x4-third.bin`:

| Region | Offset | Size | Result |
|---|---|---|---|
| Bootloader | 0x0 | 0x8000 | Digest matched |
| Partition table | 0x8000 | 0x1000 | Digest matched |
| otadata | 0xE000 | 0x2000 | Digest matched |
| app0 (stock reader) | 0x10000 | 0x7E0000 | Digest matched |
| app1 (erased) | 0x7F0000 | 0x7E0000 | Digest matched |
| coredump (erased) | 0xFE4000 | 0x1C000 | Digest matched |

**Established:**
- These six regions cover the whole flash except `nvs` (0x9000–0xE000) and `littlefs` (0xFD0000–0xFE4000), so the full-image mismatch lies **only in the stock reader's data**.
- The system is intact: the bootloader, partition table, otadata and app are exactly those of the backups.
- `nvs` and `littlefs` were not compared, and were never read raw.

**Consequence (D-026):** `x4-third.bin` is no longer the device's current state. Before any restore test, the owner makes a fresh full backup. Then a `verify-flash` of that new file (digest only) confirms it matches the device, and it becomes the restore image.

**Preflight verdict: GO for the device's system state and for the read-only tooling.** It is **NO-GO for gate 1**, which needs:
1. a fresh backup verified against the device;
2. an off-disk copy;
3. decisions D-015 to D-026 confirmed;
4. a separate authorisation.

### Update: fresh backup `x4-fourth.bin` checked (2026-12-16, 11:23, owner's go)

The owner read a fresh full backup, `x4-fourth.bin` (16 MiB), with the CrossPoint web tool, then re-attached the device to WSL.

**Offline** (`flashimg inspect` and `flashimg diff` against `x4-third.bin`):
- the partition table is valid and the device boots app0;
- the six system regions are identical;
- the files differ in 5 blocks only: 1 in `nvs`, where the item `fw/off_min` was rewritten (names only, values not read), and 4 in `littlefs`.

**On the device** (digest only, `--after no-reset-stub`):

| Check | Result |
|---|---|
| `verify-flash 0x0 x4-fourth.bin` (16 MiB) | Digest mismatch |
| Six system regions (same region files; checked identical to `x4-fourth.bin`) | All six matched |

**Why the full image differs (hypothesis, strong).**
- The owner changed the sleep setting on the reader around the time of the backup: « je suis allé mettre la veille à 999 au lieu de 20 ».
- That setting lives in `nvs` (most likely `fw/off_min`). The reader also rewrites `littlefs` while it runs.
- Settings are data, not firmware: no app or bootloader byte changed.
- A full-image match is only possible if the reader does not run between the backup and the check. This will rarely hold.

**Gate 0 verdict: passed** under D-027. `x4-fourth.bin` is the restore image: its system regions match the device. The owner says the four backups are now also copied off this disk. If `x4-fourth.bin` is restored, the reader's settings and data come back as they were at backup time.

## 10. Gate 1: restore test done (2026-12-16, 11:55–11:57, authorisation 1)

The owner woke the device, attached it to WSL and said « Go, étape 1 ». The commands were those of [flash-procedure.md](flash-procedure.md) §4b.

| Command | Result |
|---|---|
| `flash-id` (`--after no-reset-stub`) | Passed: 16 MB, manufacturer 0x0b, device 0x4018 |
| `write-flash` of `x4-fourth.bin` at 0x0, size, mode and frequency kept | 16 MiB written in 71.6 s (4.3 MB compressed); `Hash of data verified.` |
| `verify-flash 0x0 x4-fourth.bin`, then hard reset | `Verification successful (digest matched).` The full image matched for the first time, because the reader did not run in between |

**Established:**
- The owner reports that the stock reader restarted normally (« Oui, le lecteur a bien redémarré »).
- The device held no personal data before the restore.
- The rollback path is proven on this device. Gate 1: **passed**.

**Next:** gate 2, RC1 at 0x10000. D-016 was accepted by the owner the same day; the step needs its own authorisation.

## 11. Gate 2: RC1 installed and booted (2026-12-16, 12:02–12:04, authorisation 2)

The owner accepted D-016, woke and attached the device, and said « Go étape 2 ». The commands were those of [flash-procedure.md](flash-procedure.md) §5.

| Command | Result |
|---|---|
| Hashes of the RC1 folder (`sha256sum -c SHA256SUMS`) and offline `check-app` against `x4-fourth.bin` | 4 of 4 OK; PASS, 1 warning (ESP-IDF 6.1 bootloader, 5.5 app) |
| `flash-id` (`--after no-reset-stub`) | Passed |
| `write-flash` of `firmware.bin` at 0x10000 | 5 620 608 B written in 39.9 s; `Hash of data verified.` |
| `verify-flash` of the bootloader, partition table, otadata and `firmware.bin`, then hard reset | 4 of 4 `digest matched`: RC1 written; the bootloader, partition table and otadata are unchanged (D-016) |

**Established:**
- The owner reports that CrossPoint boots. The home screen shows « No Open Book », Browse Files, Library, File Transfer and Settings.
- The stock ESP-IDF 6.1 bootloader starts the ESP-IDF 5.5 app. This removes the last warning of the offline check.

**Not yet seen:** the Pocket Brain screens (identity, server, pairing) and the first-run measures. Rollback stays the gate 1 write of `x4-fourth.bin`.

### First run: Pocket Brain screen, pairing and MCP (2026-12-16, afternoon)

**Established:**
- **Wi-Fi and server.** The owner joined Wi-Fi from the screen. It shows the HTTPS address, the IP, the pin prefix, the note count, the agent count and the free memory.
- **Pin.** The pin prefix on the screen equals the SHA-256 of the public key served on port 8765, as computed on the computer. The owner checked it.
- **TLS.** The server speaks TLS 1.2 (ECDHE-ECDSA-AES256-GCM-SHA384) with a self-signed `pocketbrain.local` certificate. The first handshake took more than 15 s and the next connection was refused. Later handshakes took 0.5 s (hypothesis: the first one ran while the screen was busy or the server was starting).
- **Pairing.** It worked: `tools/pb-pair.sh` with read scope, approved on the device. The token is stored with mode 600 and never printed.
- **MCP.** `initialize` answers as server `pocket-brain` 0.2.0. `tools/list` returns 4 tools in 0.4 s. `pb_list_notes` answers `No notes.`, because the card has no PARA notes yet.

**Defect found (RC1, X4 Pro):** the pairing and approval could not be reached by default.
- The X4 Pro has only two physical navigation keys, Left and Right, plus Power. OK and Back come from the touch screen and the capacitive Home key (FreeInk `BoardConfig`).
- The Pocket Brain screen only reads the logical Confirm button. It has no touch target, and the owner saw no button hint.
- Workaround used: Settings → Controls → power **Double click = Confirm**. A double click then opens the pairing QR and approves the agent.
- Fix for RC2: touch targets for Pair, Approve and Deny, and visible hints on touch boards.

### First notes and searches on the device (2026-12-16, afternoon)

**Established:**
- **Write pairing.** A second agent was paired with read and write scope, approved on the device.
- **Pairing script fix.** The first write pairing attempt failed: `tools/pb-pair.sh` treated one failed poll as a refusal. It now retries up to 5 transport errors and prints the device's real answer (denied, expired or unknown). `make e2e` passes.
- **Test data.** Six of the owner's Second Brain notes about this project went to `Inbox/` with `pb_capture_note`: decisions, pitfalls, a directive and a journal, in French and English, about 9 KB, no secrets. Each took 0.7–1.2 s.
- **Index and search.** `pb_list_notes` lists 6 notes. Each search answered in about 0.45 s, network and TLS included, and the right note came first every time:

| Query | Top hit (BM25 score) |
|---|---|
| `eFuse esptool` | the esptool and eFuse pitfall (5.0) |
| `mémoire PSRAM budget` | the index-size pitfall (3.48) |
| `OAuth jetons` | the Loop 002 decisions (2.23) |
| `touch screen pairing` | the first-pairing journal (7.17) |
| `tunnel OpenAI` | the V1/V2 directive (3.0) |

**Minor defect:** the capture file name drops accented letters instead of folding them: « Décisions » becomes `d-cisions-…`. Fix in RC2 (fold é to e).


## 12. RC2 installed: touch pairing on the X4 Pro (2026-12-16, afternoon, authorisation « go RC2 »)

RC2 (PR #3) fixes the X4 Pro defect found on the first run. The CI built it: 4 of 4 jobs green. The owner attached the device and answered « Oui, go RC2 ». The commands were those of gate 2 ([flash-procedure.md](flash-procedure.md) §5).

| Command | Result |
|---|---|
| Hashes of the RC2 folder (`sha256sum -c SHA256SUMS`) and offline `check-app` against `x4-fourth.bin` | 4 of 4 OK; PASS, 1 known warning (ESP-IDF 6.1 bootloader, 5.5 app) |
| `flash-id` (`--after no-reset-stub`) | Passed: ESP32-S3 v0.2, 16 MB flash, 8 MB PSRAM |
| `write-flash` of `firmware.bin` (5 624 992 B, SHA-256 `a74b96ea…`) at 0x10000 | Written in 40.0 s; `Hash of data verified.` |
| `verify-flash` of the bootloader, partition table, otadata and `firmware.bin`, then hard reset | 4 of 4 `digest matched` |

**Established (owner's report):**
- CrossPoint boots on RC2, and the Pocket Brain screen shows the touch hint at the bottom.
- A tap opens a menu with « Pair an agent » and « Agents ».
- **Both agents paired under RC1 are still listed**, with their scopes (read, and read and write). So the NVS tokens survived the app update, as D-016 expected.
- From the agent list, a tap gives Cancel or Revoke.
- No power double-click is needed any more.

**Defect found after the RC2 install (established):** every TLS handshake was reset.
- The device accepted the TCP connection, read the client hello, then closed it: 0 bytes back, no certificate. This happened on 7 tries over several minutes, and again after the owner re-entered the screen.
- The screen showed 42 KB of free internal RAM and over 7 MB of PSRAM.
- The x4pro profile builds on the prebuilt Arduino core. Its sdkconfig sets `CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC` and `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`. So mbedTLS may use internal RAM only, about 45 KB per handshake, and every block under 4 KB also stays internal.
- Hypothesis for why RC1 worked: the card was empty when its server started. RC2 loads the 6 notes at boot, and the small blocks of the index stay internal.

## 13. RC2.1 installed: TLS works again (2026-12-16, evening, authorisation « Oui, go RC2.1 »)

Fix (commit `f807959`, PR #3):
- While the service rebuilds the index and handles a request, `malloc()` prefers PSRAM for every size. The default threshold comes back afterwards.
- One TLS session at a time.
- The screen also shows the largest free internal block.
- MCP server 0.3.1.

| Command | Result |
|---|---|
| CI run 49912016300 | 4 of 4 jobs green |
| Hashes of the RC2.1 folder and offline `check-app` against `x4-fourth.bin` | 4 of 4 OK; PASS, 1 known warning |
| `flash-id` | Passed |
| `write-flash` of `firmware.bin` (5 625 040 B, SHA-256 `42ff2577…`) at 0x10000 | Written in 40.2 s; `Hash of data verified.` |
| `verify-flash` of the bootloader, partition table, otadata and `firmware.bin`, then hard reset | 4 of 4 `digest matched` |

**Established:**
- **Memory.** The Ready screen showed « 88 KB (max 47) + PSRAM 7339 KB ». Free internal RAM went from 42 KB to 88 KB with the same 6 notes.
- **MCP.** `initialize` answers as `pocket-brain` 0.3.1, in 0.45 s, on the first try.
- **Search.** Three searches each answered in 0.41–0.49 s. `pb_list_notes` lists the 6 notes.

**Open:**
- **The margin is thin.** The largest internal block is 47 KB for a need of about 45 KB. The internal RAM is fragmented, so any new feature that uses TLS needs to measure this first. That includes the AI archivist (D-028), which needs an outgoing HTTPS client.
- **Layout.** The owner finds the layout « pas parfaite »; details still to collect.

## 14. RC4 installed: Pocket Habit on the device (2026-12-16, night, authorisation « let's go »)

RC3 (Loop 008) was built and verified but never installed: the owner asked for the dashboard and the journal first, so RC4 (Loops 008 and 009, PR #4) replaced it. The owner attached the device and said « si t'es prêt pour le RC4, let's go ».

| Command | Result |
|---|---|
| CI run 49941859219 | 4 of 4 jobs green |
| Hashes of the RC4 folder and offline `check-app` against `x4-fourth.bin` | 4 of 4 OK; PASS, 1 known warning |
| `flash-id` | Passed |
| `write-flash` of `firmware.bin` (5 673 104 B, SHA-256 `2a53edd9…`) at 0x10000 | Written in 40.5 s; `Hash of data verified.` |
| `verify-flash` of the bootloader, partition table, otadata and `firmware.bin`, then hard reset | 4 of 4 `digest matched` |

**Established (owner's report):** the Pocket Habit screen works on the device: « j'aime ce que je vois. Je pense que ça peut fonctionner. »

**Owner's feedback, for the next loop:**
- Logging a habit is not clear enough: the lists « personal project », then « 5 min, 10 min… » lack context.
- He wants a much richer screen, « un dashboard de vie », with a clearer touch interface.

**Not yet tested on the device:**
- that a read-only agent does not see the habit notes;
- pairing with `--habits --write`, then `pb_habit_log`, `pb_habit_summary` and `pb_habit_setup` over MCP.

## 15. RC5 installed (2026-12-17, 12:12, authorisation « Go RC5 »)

The owner asked for RC5 on 2026-12-16: « Si on est rendu au RC5, let's go. Lance le RC5. Dis-moi quand il faut que je branche mon device. » That go covered the build. On 2026-12-17 he plugged the reader in and asked: « Est-ce qu'on était prêt à pousser RC5 dessus? Valide bien avant. » That was not yet a go for the write. The checks of the first table were run again without opening the reader's port; then, offered three choices (install, check the reader only, not now), he took « Go RC5 ».

**Checked again before the install (on a computer):**

| Item | Result |
|---|---|
| Hashes of the RC5 folder | 4 of 4 OK; `firmware.bin` 5 738 624 bytes, SHA-256 `38d2d568cac421d6e140cc3c55a5d5d3e9657d22d322688f6bca9a8b976cac26` |
| What it was built from | The clean commit `fae1103`. No file of the firmware or of the libraries differs between that commit and `main` |
| CI on `main` (run 50095068843) | 4 of 4 jobs pass; its two firmware builds give the same `firmware.bin` bytes (D-023) |
| Offline `check-app` against `x4-fourth.bin` | PASS, 1 known warning (ESP-IDF 6.1 bootloader, 5.5 app), as for RC1 to RC4 |
| Restore image | Present, 16 MB; the region files used by the verify step (bootloader, partition table, otadata) are equal to it |
| Way back | The RC4 folder passes its hashes, 4 of 4 |
| The reader, as WSL sees it | Attached as the USB JTAG/serial unit, no program holding the port; esptool 5.3.0 |

**The install:**

| Command | Result |
|---|---|
| `flash-id` | Passed: ESP32-S3, 16 MB flash |
| `write-flash` of `firmware.bin` at 0x10000 | Written in 40.9 s; `Hash of data verified.` |
| `verify-flash` of the bootloader, partition table, otadata and `firmware.bin`, then hard reset | 4 of 4 `digest matched` |

Only app0 was written. **Established:** the bytes on the reader are RC5's. **Not established yet:** anything about how RC5 behaves on the reader; the list below waits for the owner's report.

**What to check on the device.** None of it could be checked before the install:

- The reader starts, and Home → File Transfer → Pocket Habit opens on the Today page.
- **The look:** the two greys, the thin frames, the big number, the companion; ghosting after ten taps.
- **Touch:** each tile button, the four small tiles of the bad habits, the 1 to 10 cells of the check-in, the arrow at the top left.
- **Speed:** opening (31 days are read), one tap on a tile, saving a check-in.
- **A morning routine to the end**, then the notes on the card: a check-in note and `<date>-day.md` under `Areas/Habits/`.
- **A session:** start, leave Pocket Habit, come back, end; the minutes are counted.
- **Undo** after two taps.
- **RC4 data:** the check-ins and logs made under RC4 show in Trends.
- **The Pocket Brain screen** still starts its server, and the paired agents are still there.

**Rollback.** Writing RC4's `firmware.bin` again at 0x10000 goes back to RC4; its release folder is kept. RC4 ignores day notes and refuses a config with more than 8 habits (it then uses its defaults); no note is lost. The full rollback is unchanged: [flash-procedure.md](flash-procedure.md) §6.
