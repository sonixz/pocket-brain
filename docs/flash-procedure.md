# Flash and rollback procedure for the X4 Pro (release candidate)

> Loop 005, revised in Loop 006 · Last reviewed: 2026-12-16
> **Never executed.** Every command on this page writes to or reads from the device. None may run without the owner's separate, explicit authorisation for that exact step ([CLAUDE.md](../CLAUDE.md), hard rules). Claims are marked **Established**, **Proposed** or **Hypothesis**.

This page answers one question: how would Pocket Brain RC1 get onto the X4 Pro, and how would the device go back to exactly its current state? The order matters. **The restore path is proven first, with the owner's own backup, before Pocket Brain is written.**

```mermaid
---
title: Order of the first device writes (scope: RC1, none executed) · Last reviewed: 2026-12-16
---
flowchart TD
  A["Two equal backup reads (done), copy off this disk, esptool on Windows (owner)"] --> Z{"Authorisation 0: read-only check"}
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

**Proposed:** run esptool on **Windows directly**, not through usbipd. The owner's own backup worked from Windows with Web Serial, while esptool through usbipd failed twice (Loop 002).

```powershell
python -m venv $HOME\pb-flash ; & $HOME\pb-flash\Scripts\Activate.ps1   # the `py` launcher is not installed here
pip install esptool==5.3.0          # the version PlatformIO pins for this build
esptool version
```

`COMx` below is the port Windows shows for the X4 Pro in Device Manager (USB Serial Device, VID 303A). It was COM7 on 2026-12-16, but check it again on the day. Below, `<backup.bin>` is `C:\Backup\x4-fourth.bin` (D-027) and `<rc1>` is the RC1 folder. usbipd must not have the device attached to WSL: `usbipd list` must show it as `Shared` or `Not shared`, not `Attached`.

## 4. Gate 0: read-only check (authorisation 0)

```powershell
esptool --chip esp32s3 --port COMx --baud 460800 flash-id
#   expect: Detected flash size: 16MB
esptool --chip esp32s3 --port COMx --baud 460800 verify-flash 0x0 <backup.bin>
#   expect: Verification successful (digest matched).
```

Nothing is written. `verify-flash` asks the chip for the digest of each region and compares it with the file.

- **It matches:** the restore test would write back exactly the bytes already on the chip.
- **Only the system regions match** (D-027, the usual case): the reader has rewritten its settings and data since the backup; gate 0 passes.
- **It fails in a system region:** stop. The owner reads a fresh backup and repeats gate 0. A write is never forced over a mismatch.

## 4b. Step C: restore test (authorisation 1)

```powershell
esptool --chip esp32s3 --port COMx --baud 460800 flash-id
#   expect: Detected flash size: 16MB   (esptool 5.3.0 prints the size this way)
esptool --chip esp32s3 --port COMx --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 <backup.bin>
esptool --chip esp32s3 --port COMx --baud 460800 verify-flash 0x0 <backup.bin>
#   expect: Verification successful (digest matched).   (esptool 5.3.0 source, cmds.py)
```

Then unplug, power on, and check that the stock reader starts with the owner's account and books as before.

`--flash-mode keep --flash-freq keep --flash-size keep` (the defaults in esptool 5.3.0, written out on purpose) stops esptool from editing the bootloader header, so the bytes written are exactly the backup's. A 16 MB write at 460 800 baud takes about 4–6 minutes *(hypothesis)*.

## 5. Step F: install RC1 (authorisation 2)

```powershell
cd <rc1>
Get-FileHash firmware.bin -Algorithm SHA256       # must equal SHA256SUMS
esptool --chip esp32s3 --port COMx --baud 460800 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 firmware.bin
esptool --chip esp32s3 --port COMx --baud 460800 verify-flash 0x10000 firmware.bin
```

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

**If the device no longer answers on USB**, put it in download mode and repeat the rollback.

- **Hypothesis, never tried:** GPIO0 is the Left button ([x4pro-flash-map.md](x4pro-flash-map.md)), so holding Left while powering on should enter download mode.
- **Established:** USB download mode works. Three full reads went through it.
- **Other route:** the vendor and CrossPoint web flashers. The CrossPoint web tool made the backups; it has never written to this device.

## 7. What this page does not cover

- Secure Boot, flash encryption and any eFuse: never (D-007).
- Writing a new bootloader or partition table: not needed (D-016).
- Over-the-air updates: CrossPoint has OTA, but Pocket Brain RC1 is not published as an update.
