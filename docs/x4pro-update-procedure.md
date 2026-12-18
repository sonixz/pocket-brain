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
esptool --chip esp32s3 --port <COM or /dev/ttyACM0> --before default-reset --after hard-reset flash-id
```

- **Expect:** 16MB, manufacturer 0x0b, device 0x4018.
- **Stop on anything else.** The MAC address esptool prints is never shown or kept.

## Phase 2 · Full backup, read-only (authorisation 2: read 16 MB)

1. Read the whole flash twice, into two new files in the Hub's data folder (`backups/`, outside every repository):
   ```text
   esptool ... --before default-reset --after no-reset-stub flash-id
   esptool ... --before no-reset --after no-reset-stub read-flash 0x0 0x1000000 <A>
   esptool ... --before no-reset --after hard-reset   read-flash 0x0 0x1000000 <B>
   ```
2. SHA-256(A) must equal SHA-256(B). Otherwise stop, keep both, and nothing is written.
3. Check A offline (the Hub does it itself with `hub/pocket_hub/dump.py`, the same reading as `tools/flashimg/flashimg.py inspect`):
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

## How the Hub runs it (built in Loop 019, tested against a fake esptool, never run on the reader)

The owner's choices of 2026-12-17: esptool on **native Windows** (D-064); `subprocess` allowed in **one module**, `esptool_exec.py` (D-065).

**Once, on Windows:**

```text
py -m pip install esptool==5.3.0
```

esptool is GPLv2. The Hub starts it as a separate program and does not ship it.

**One command per phase**, from `hub\`. Each phase is its own plan: the command prints every step, then asks for the plan's phrase. Anything else typed stops the phase before the reader is touched.

| Phase | Command | What runs | The reader afterwards |
|---|---|---|---|
| 1 | `python -m pocket_hub hardware identify --port COM7` | `flash-id` | restarts into its firmware |
| 2 | `python -m pocket_hub hardware backup --port COM7` | `flash-id`, then `read-flash 0x0 16MB` twice into the Hub's `backups\` folder | restarts |
| 3 | `python -m pocket_hub hardware flash rc6 --port COM7` | `flash-id`, `write-flash 0x10000`, `verify-flash` | restarts into RC6 |

After phase 2, the Hub checks:

- the two SHA-256 are equal;
- the backup is 16 MB;
- the partition table and its MD5;
- the app is at 0x10000;
- otadata boots 0x10000;
- the app is ESP32-S3.

It keeps one file and a record next to it.

Before phase 3 it checks again:

- the release is verified on this computer, and the image's SHA-256 is recomputed;
- the backup was taken by this Hub, is less than 24 h old and still passes every check, including « the new image fits app0 ».

**What the Hub refuses or stops on:**

| Case | What happens |
|---|---|
| The port is not listed by Windows as « possibly your X4 Pro » (303A:1001) | Refused, nothing opened. |
| esptool does not answer `version` | Refused, nothing opened. |
| The flash id is not 16MB / 0b / 4018 | Stops. |
| The two reads differ | Stops, both kept. |
| A write without « Hash of data verified » | Stops before `verify-flash`. |
| Restore | Not in the Hub: it stays the manual §4b of `docs/flash-procedure.md`. |

**What is never kept:** esptool's output. It is read for the flash id and the two verification lines, then dropped, because it carries the chip's MAC address.

**The journal:** every event (planned, confirmed, refused, executed) is appended to `journal.jsonl` in the Hub's data folder.

**What the tests enforce** (`test_safety.py`):

- the module only calls `subprocess.run`, with `shell=False`;
- its strings name no `erase`, `efuse`, `burn`, `write-mem`, `load-ram`, `--force` or `no-stub`;
- no other module imports `subprocess`.

**The page stays a simulation.** Hub 0.5.0 serves the same dry-run page; the real phases exist only in this terminal command.

- **No physical step is ever automated past a refusal**, and the Hub never retries a write on its own.
- **Phase 1 run on the owner's reader, 2026-12-17, on the owner's go:** native Windows, esptool 5.3.0, `hardware identify --port COM7` (port listed as 303A:1001, « possibly your X4 Pro »). Result: flash-id 16MB, manufacturer 0x0b, device 0x4018, as expected; the reader restarted. Journal: planned, confirmed, executed; no MAC kept. Phases 2 and 3 not run.
- **Phases 2 and 3 need the owner's go**, each at the moment it runs.
- **Where the data folder really is:** with the Microsoft Store Python, Windows redirects `%LOCALAPPDATA%\PocketHub` to `%LOCALAPPDATA%\Packages\PythonSoftwareFoundation.Python.3.13_<id>\LocalCache\Local\PocketHub`. Journal and backups go there. Pass `--data-dir` to choose another folder.
