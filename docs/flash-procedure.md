# Flash and rollback procedure for the X4 Pro (release candidate)

> Loop 005, revised in Loops 006 and 007a (WSL commands) · Last reviewed: 2026-12-16
> **Never executed.** Every command on this page writes to or reads from the device. None may run without the owner's separate, explicit authorisation for that exact step ([CLAUDE.md](../CLAUDE.md), hard rules). Claims are marked **Established**, **Proposed** or **Hypothesis**.

This page answers one question: how would Pocket Brain RC1 get onto the X4 Pro, and how would the device go back to exactly its current state? The order matters. **The restore path is proven first, with the owner's own backup, before Pocket Brain is written.**

```mermaid
---
title: Order of the first device writes (scope: RC1, none executed) · Last reviewed: 2026-12-16
---
flowchart TD
  A["Backup verified and copied off this disk (done), device attached to WSL (owner)"] --> Z{"Authorisation 0: read-only check"}
  Z --> V["flash-id, then verify-flash of x4-fourth.bin: no write (done, D-027)"]
  V --> B{"Authorisation 1: restore test"}
  B --> C["Write x4-fourth.bin back over the whole flash, then verify it"]
  C --> D{"Device boots and works as before?"}
  D -- no --> X["Stop. Use the vendor or CrossPoint recovery tools; report"]
  D -- yes --> E{"Authorisation 2: install RC1"}
  E --> F["Write firmware.bin at 0x10000, then verify it"]
  F --> G{"RC1 boots, screens and agent server work?"}
  G -- yes --> H["Keep RC1; measure heap, handshake, index time"]
  G -- no --> I["Rollback = the same full write as step C"]
```

*Each diamond is a decision only the owner makes. Gate 0 writes nothing but still resets the chip into download mode, so it needs its own authorisation. The current state of each gate is in [pre-flash-readiness.md](pre-flash-readiness.md). The rollback in the last box is the very write tested in step C, so by then it has worked once on this device. Nothing here touches eFuses, the bootloader or the partition table.*

## 1. What gets written, and what never does

| Region | Offset | RC1 install | Rollback |
|---|---|---|---|
| Bootloader (vendor, ESP-IDF 6.1) | 0x0 | Kept | Rewritten with identical bytes from the backup |
| Partition table | 0x8000 | Kept | Same |
| NVS (vendor data, Wi-Fi, CrossPoint and Pocket Brain settings) | 0x9000 | Kept; CrossPoint and Pocket Brain add their own namespaces | Back to the backup's content: Pocket Brain's key and tokens disappear |
| otadata | 0xE000 | Kept (boots app0) | Same |
| app0 | 0x10000 | **firmware.bin (5.6 MB) written here** | Vendor app back |
| app1, coredump | 0x7F0000, 0xFE4000 | Kept (erased) | Same |
| littlefs (vendor data) | 0xFD0000 | Kept: CrossPoint only looks for a SPIFFS partition | Same |
| eFuses | — | **Never** | **Never** |

*Established* by reading the backup offline ([x4pro-flash-map.md](x4pro-flash-map.md)) and CrossPoint's code. *Hypothesis:* CrossPoint, built for ESP-IDF 5.5, starts under the vendor's ESP-IDF 6.1 bootloader. CrossPoint documents this one-write install for the X4 Pro, but this project has not seen it work.

## 2. Preconditions (all must be true)

1. Two full reads of the flash have the same SHA-256. **Done in Loop 006:** `x4-second.bin` and `x4-third.bin` are equal. The first read differs only in `nvs` and `littlefs` because the stock reader ran in between ([pre-flash-readiness.md §1](pre-flash-readiness.md#1-the-three-backups)). The hashes are never published.
2. A copy of the restore image `x4-fourth.bin` (D-027) is kept on another disk or a USB key, outside the repository and outside WSL's temporary folders. **Done** (owner, 2026-12-16).
3. The RC1 folder passes `sha256sum -c SHA256SUMS`, and the SHA-256 of `firmware.bin` matches [release-candidate.md](release-candidate.md).
4. The device is charged above 50 % and stays on USB during every write.
5. The owner gave an explicit authorisation for **that** step: restore test, or install.

## 3. Tool and connection

**Established (Loop 007a, D-027):** esptool 5.3.0 from PlatformIO, in WSL, reaches the device through usbipd. Gate 0 ran this way. Esptool is not installed on Windows; the earlier proposal to run it there is dropped.

Before each step:
1. The owner wakes the device. The stock reader drops USB when it sleeps; a long sleep delay helps.
2. The owner attaches it to WSL from PowerShell: `usbipd attach --wsl --busid <busid>`. The busid is the 303a:1001 line of `usbipd list`; it was `2-1` on 2026-12-16.
3. In WSL, `/dev/ttyACM0` exists and no program holds it (`fuser /dev/ttyACM0` prints nothing).

```bash
PY=~/.platformio/penv/bin/python           # esptool 5.3.0, pinned by PlatformIO
ET="$PY -m esptool --chip esp32s3 --port /dev/ttyACM0"
BACKUP=/mnt/c/Backup/x4-fourth.bin         # the restore image (D-027)
```

**How the connection is held.**
- The first command uses `--before default-reset --after no-reset-stub`: it resets the chip into download mode, loads the flasher stub into RAM and leaves it running.
- The next commands use `--before no-reset`. They talk to the stub already running, so the stock reader cannot start in between and drop USB.
- Only the last command resets the chip (`--after hard-reset`).

**Output.** esptool prints the MAC address, and on a failed write the MD5 of the file. Both stay out of every report.

## 4. Gate 0: read-only check (authorisation 0, done in Loop 007a)

```bash
$ET --before default-reset --after no-reset-stub flash-id
#   expect: 16MB, manufacturer 0x0b, device 0x4018
$ET --before no-reset --after no-reset-stub verify-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 $BACKUP
```

Nothing is written. `verify-flash` asks the chip for the MD5 of each region and compares it with the file. Raw data is read only with `--diff`, which is never used here.

- **The full image matches:** the restore would write back exactly the bytes already on the chip.
- **The full image differs** (D-027, the usual case): repeat `verify-flash` per system region, with region files cut from the backup:
  - bootloader 0x0;
  - partition table 0x8000;
  - otadata 0xE000;
  - app0 0x10000;
  - app1 0x7F0000;
  - coredump 0xFE4000.

  If all six match, only the reader's settings and data changed, and gate 0 passes.
- **A system region differs:** stop. A write is never forced over a mismatch.

## 4b. Step C: restore test (authorisation 1)

```bash
$ET --before default-reset --after no-reset-stub flash-id
$ET --before no-reset --after no-reset-stub write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 $BACKUP
#   expect: Hash of data verified.   (write-flash always checks the MD5 after writing, esptool 5.3.0 cmds.py)
$ET --before no-reset --after hard-reset verify-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 $BACKUP
#   expect: Verification successful (digest matched).   (the full image this time: the reader has not run)
```

**What each option does.**
- `write-flash` erases and writes the 16 MiB, then compares the MD5 of the file with the chip's.
- `--flash-mode keep --flash-freq keep --flash-size keep` stops esptool from editing the bootloader header, so the bytes written are exactly the backup's. These are the defaults in 5.3.0, written out on purpose.
- Never used: `--force`, `--erase-all`, `erase-flash`, `--diff-with`, `--encrypt`, and any `efuse`, `write-flash-status` or `--no-stub` command.

**Then.** The final hard reset starts the stock reader. If it does not leave USB on its own, the owner unplugs it and powers it on. The owner checks that the reader starts with the account, books and settings of the backup time. The reader's settings, the sleep delay included, come back to their value at backup time.

*Hypothesis:* the write takes a few minutes over USB-Serial/JTAG. If the link drops during the write, the chip is in download mode with part of the flash new: re-attach, rerun the same three commands. The ROM download mode does not depend on the flash content.

## 5. Step F: install RC1 (authorisation 2)

```bash
RC1=build/release/pocket-brain-x4pro-rc1
(cd $RC1 && sha256sum -c SHA256SUMS)                 # must print OK for firmware.bin
$ET --before default-reset --after no-reset-stub flash-id
$ET --before no-reset --after no-reset-stub write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 $RC1/firmware.bin
$ET --before no-reset --after hard-reset verify-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 $RC1/firmware.bin
```

Only app0 is written. The bootloader, the partition table, otadata, nvs and littlefs stay as they are (D-016).

**What to check after the first boot.** Each item is a first-run measure, carried over from Loops 003 and 004:

- CrossPoint's home screen, buttons, an EPUB, and Wi-Fi.
- File Transfer → Pocket Brain:
  - the identity is made (time it);
  - notes are indexed (count, time);
  - the server starts;
  - the pin is shown.
- From the computer, pairing with `tools/pb-pair.sh`, then a search with Claude Code.
- The free internal RAM shown on the Ready screen, before and during a TLS handshake.

## 6. Rollback

The rollback is the step C write: the full backup back at 0x0, then `verify-flash`. It removes Pocket Brain completely, including its NVS key and tokens.

Afterwards, delete `~/.config/pocket-brain/pocketbrain.local.*` on the computers. Those tokens no longer exist on the device.

**If the device no longer answers on USB** (for example RC1 does not boot, or resets in a loop), first try the same commands again: `--before default-reset` resets through the USB-Serial/JTAG peripheral, which works while the chip is powered *(hypothesis for a crashing app)*. If that fails, put it in download mode by hand and repeat the rollback.

- **Hypothesis, never tried:** GPIO0 is the Left button ([x4pro-flash-map.md](x4pro-flash-map.md)), so holding Left while powering on should enter download mode.
- **Established:** USB download mode works. Three full reads went through it.
- **Other route:** the vendor and CrossPoint web flashers. The CrossPoint web tool made the backups; it has never written to this device.

## 7. What this page does not cover

- Secure Boot, flash encryption and any eFuse: never (D-007).
- Writing a new bootloader or partition table: not needed (D-016).
- Over-the-air updates: CrossPoint has OTA, but Pocket Brain RC1 is not published as an update.
