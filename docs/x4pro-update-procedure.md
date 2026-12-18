# X4 Pro update RC5 → RC6 through Pocket Hub: the real procedure (APPROVED by the owner on 2026-12-17, not run)

Loop 018, 2026-12-17. **The owner approved this procedure on 2026-12-17 (D-063). Nothing on this page has been run.** Approving the procedure is not an authorisation to run it: each phase below still needs its own go at the moment it runs. Pocket Hub 0.4.0 has only the dry-run executor.

- Every phase below that touches the reader needs the owner's **own, separate authorisation for that exact phase**. That is the CLAUDE.md rule.
- The commands are the ones `docs/flash-procedure.md` already established with esptool 5.3.0 (Loop 007a, D-027). This page says how the Hub would drive them, and what it would check between them.

## Phase 0 · On the computer only (built, no authorisation needed)

1. The release is verified by the Hub:
   - manifest, `SHA256SUMS`, size and SHA-256 recomputed;
   - image header ESP32-S3;
   - all 8 compatibility checks pass;
   - `upgrade_from` contains `rc5`.
2. The owner picks the port in the read-only USB list (D-039): VID:PID `303A:1001`, « possibly your X4 Pro ».
3. The Hub shows the whole plan: each phase, each command, the digests. The owner reads it.

## Phase 1 · Identify the reader (authorisation 1: open the port, reset into download mode)

```text
esptool --chip esp32s3 --port <COM or /dev/ttyACM0> --before default-reset --after no-reset-stub flash-id
```

- **Expect:** 16MB, manufacturer 0x0b, device 0x4018.
- **Stop on anything else.** The MAC address esptool prints is never shown or kept.

## Phase 2 · Full backup, read-only (authorisation 2: read 16 MB)

1. Read the whole flash twice, into two new files in the Hub's data folder (`backups/`, outside every repository):
   ```text
   esptool ... --before no-reset --after no-reset-stub read-flash 0x0 0x1000000 <A>
   esptool ... --before no-reset --after no-reset-stub read-flash 0x0 0x1000000 <B>
   ```
2. SHA-256(A) must equal SHA-256(B). Otherwise stop, keep both, and nothing is written.
3. Check A offline with `tools/flashimg/flashimg.py inspect`:
   - partition table MD5 valid;
   - otadata selects **app0**;
   - app0 holds a valid image.
4. Run `flashimg.py check-app A <rc6>/firmware.bin`:
   - same chip;
   - the image fits in app0 as this dump's table defines it;
   - the boot slot is the one at 0x10000.
   - If otadata selects app1, **stop**: the write would go to the slot that does not boot. That case needs its own decision.
5. The backup's SHA-256 and time go into the journal. It is the backup the plan names; it is valid for 24 hours.

## Phase 3 · Write the app (authorisation 3: write at 0x10000 only)

The plan (`flash_app`) is rebuilt with this backup's digest. Its id is shown, and the owner types its phrase. Then:

```text
esptool ... --before no-reset --after no-reset-stub write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 <rc6>/firmware.bin
esptool ... --before no-reset --after hard-reset   verify-flash --flash-mode keep --flash-freq keep --flash-size keep 0x10000 <rc6>/firmware.bin
```

- Just before the write, the Hub recomputes the SHA-256 of `firmware.bin` and compares it with the plan. A changed file stops everything.
- Nothing outside 0x10000 to 0x10000 + image size is written.
- **No erase command exists in the Hub:** erase and eFuse operations cannot be expressed (D-035).

## Phase 4 · After (the owner looks at the reader)

- The reader restarts into RC6. The owner checks the screen, the version in Settings, and that the notes on the SD card are intact.
- Optional: an MCP `pb_status` call shows the new version. That is read-only and uses the existing paired token.
- The journal records the result. **Only the owner's eyes validate the hardware.**

## Rollback (each one its own authorisation)

| Case | Action |
|---|---|
| RC6 runs but is wrong | Write RC5's verified `firmware.bin` at 0x10000 (same commands as Phase 3). |
| The reader does not start | The full backup A at 0x0, as in `docs/flash-procedure.md` §4b, with `verify-flash` over the whole image. |
| The reader does not answer on USB | Download mode by hand (BOOT button), then the same. |

## How the Hub would run it (to build in a later loop, after approval)

- **A `EsptoolExecutor`**, next to `DryRunExecutor`:
  - fixed argument lists, no shell;
  - only the five commands above, with values taken from the plan;
  - the port is the one the owner chose.
  - It needs a change to D-035 and to the safety tests, so that `subprocess` is allowed in exactly one module. That is a decision for the owner.
- **One phase at a time:** each phase is its own plan with its own phrase. Between phases the Hub shows what it read (flash id, both digests, `check-app`) and stops on any difference.
- **Where esptool runs:**
  - Established today: WSL plus usbipd (D-027).
  - Open question: esptool on native Windows, where the Hub already lists the port. It needs the owner's choice, and a licence check (esptool is GPLv2; it is run as a separate program, not shipped inside the Hub).
- **No physical step is ever automated past a refusal**, and the Hub never retries a write on its own.
