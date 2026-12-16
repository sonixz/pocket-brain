# Backup and recovery plan

> Status: **partly executed** (Loop 002): security state read, **one** full backup made by the owner. Second read and restore test **not done**. Last reviewed: 2026-12-15.
> Every step that talks to the chip needs the owner's explicit authorisation for that step. Nothing here is run by CI or by default tooling.

Writing firmware to an e-reader can make it unusable. This plan makes sure that, before Pocket Brain writes anything, a complete and verified copy of the original firmware exists and a way to restore it is known to work.

## Where we are (Loop 002)

| Step | State | Notes |
|---|---|---|
| 1. Security state | **Done** | Secure Boot off, Flash Encryption off, download mode works ([hardware-audit.md §0](hardware-audit.md#0-loop-002-update-2026-12-15--supersedes-the-hypotheses-below)) |
| 2. Full backup, read 1 | **Done by the owner** | CrossPoint web debug tool (<https://crosspointreader.com/debug>, "Back up full flash", Web Serial in Chrome or Edge on Windows). esptool through usbipd failed twice and was not retried |
| 2. Full backup, read 2 + SHA-256 compare | **Not done** | Owner action: make a second read with the same tool, compare SHA-256 with the first; keep both private |
| 3. Restore path | Documented, **not tested** | Preferred: write the full backup back with `esptool write-flash 0 <backup>` (a write: needs a new explicit authorisation). Alternative: the CrossPoint web tools offer a restore of the official firmware; not verified by this project |
| 4. Restore test | **Not done** | Needs authorisation. Gate before any Pocket Brain or CrossPoint install |

Because one read can carry a silent USB error, a second matching read is required before the backup is trusted.

## Principles

1. **Read before write.** A full flash backup and the security report exist and are verified before the first write.
2. **Never burn eFuses.** No `espefuse.py burn_*` command, ever. eFuses are one-time and cannot be undone.
3. **Never enable secure boot or flash encryption** from this project.
4. **Backups stay private.** They are personal (they contain the MAC address, maybe Wi-Fi credentials in NVS and maybe licence data). They live outside the Git repository, for example in `%USERPROFILE%\PocketBrain-backups\` with a second copy on another disk. `.gitignore` blocks `*.bin`, `backups/` and `dumps/` as a safety net.
5. **Stop on surprise.** If a step prints something not described here (sync failure, encrypted flash, secure boot on), stop and report. Do not retry with other options.

## Plan

```mermaid
---
title: Backup before the first write (scope: one device, Loop 002) · Last reviewed: 2026-12-15
---
flowchart TD
  A[Owner confirms model and authorises read-only queries] --> B[Attach device to WSL with usbipd]
  B --> C[get_security_info: read security state]
  C -->|secure boot or flash encryption ON, or download disabled| X[STOP: report, no write. Decide with owner]
  C -->|all OFF| D[read_flash full chip to private backup folder]
  D --> E[Read again and compare SHA-256 of both reads]
  E -->|differ| X
  E -->|same| F[Store two copies + checksums outside Git]
  F --> G[Owner authorises a test write of the backup itself]
  G --> H[Restore test: write backup back, device boots stock firmware]
  H --> I[Ready for the first Pocket Brain flash]
```

The diagram shows the gate before any Pocket Brain write. The device is only ready for a Pocket Brain flash after it has proven that it can come back to its original state. It leaves out the content of the commands (below) and the vendor unlock question, which is a separate owner decision.

### Step 1 · Security state (read-only, needs a reset into download mode)

```sh
esptool.py --chip auto get_security_info > ~/pocket-brain-private/security-info.txt
```

Expected for a reflashable device: secure boot disabled, flash encryption disabled, and esptool connects. The file contains the MAC address: **private**.

### Step 2 · Full flash backup (read-only)

```sh
esptool.py --chip auto flash_id                       # flash size, e.g. 16MB
esptool.py --chip auto read_flash 0 ALL backup-1.bin  # whole chip
esptool.py --chip auto read_flash 0 ALL backup-2.bin
sha256sum backup-1.bin backup-2.bin                   # must be identical
```

Keep `backup-1.bin`, its SHA-256 and the `flash_id` output together, in two places, outside Git. A 16 MB read over USB-Serial/JTAG takes a few minutes.

### Step 3 · Restore paths (from most to least preferred)

| Path | When | Notes |
|---|---|---|
| Write the full backup back: `esptool.py --chip auto write_flash 0 backup-1.bin` | Any time the device still enters download mode | Exact original state. Only valid on the same chip if flash encryption was on (it should be off, see step 1). |
| Vendor web flasher / official firmware | If the backup is lost | CrossPoint documents reverting to the official firmware through its web flash tools. Not verified by this project. |
| Manual download mode (BOOT/GPIO9 held low at power-up on ESP32-C3) | If the running firmware no longer exposes USB | Needs opening the case or a button. Not verified on this device. |

### Step 4 · Restore test (write, needs authorisation)

Exact commands: [flash-procedure.md](flash-procedure.md) §4 (Loop 005, D-025).

Before the first Pocket Brain image, write the **backup itself** back once and confirm the device boots and behaves as before. This proves both the backup and the write path.

## What stays out of scope

- Vendor unlock tools (for example the CrossPoint "Xteink Unlocker"). Using them changes the device's state and is a separate owner decision with its own risk review.
- Any eFuse write, secure boot or flash encryption change.
- Opening the device or soldering.
