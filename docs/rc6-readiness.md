# RC6 readiness: what exists, what is installable, what is missing

Loop 021 (2026-12-18). An audit made from the repository, its branches, its pull requests and its CI artifacts. Nothing was sent to the reader, and no file of the portal stream was changed.

Each claim is marked **Established** (seen in a file, a command or a CI run, cited), **Hypothesis** or **Missing**.

> **Update, Loop 022 (2026-12-18, portal stream).** Steps 1, 2, 3 and 5 of section 4 are done on the branch `am/pocket-brain-rc6-firmware-loop-022`: RC6 is a firmware there (version 0.7.0), its release folder passes `verify-release`, and CI builds it. Sections 1 to 3 below describe the state **before** that branch and stay true wherever it is not merged. Step 4 (measurements on the reader) and steps 6 to 8 are not done: **RC6 was never run on a reader**. The answer to section 7, item by item, is in [rc6-firmware.md](rc6-firmware.md) §8. The rest of this file is the Hub stream's text, unchanged.
>
> **Update, Loop 022a (2026-12-18, portal stream).** The RC6 image was built again: the server's idle stop became a setting on the reader (D-054). The image that section 8 names, `928d8908…70ac07`, is the Loop 022 build and **is replaced**; the new digest is in [rc6-firmware.md](rc6-firmware.md) §7. Same tag `rc6`, same version `0.7.0`, same release contract. Section 8 stays as the Hub stream wrote it: it is true of the folder it checked.

## 1. The answer in one paragraph

**RC6 is not a firmware today, and nothing called RC6 can be installed.** RC6 is the name of the web portal stream (Loops 014 and 016, draft pull requests #10 and #13, the « agent B » stream). It holds:

- a C++ core, tested on a computer;
- a page, served by the computer simulator `pbsim`.

No firmware build includes it. The only installable firmware of the project is still **RC5**, built by CI on every pull request and installed on the owner's reader on 2026-12-17. Pocket Hub can therefore not offer RC6. It says so on its Firmware page, in a card marked « Not a firmware yet ».

## 2. What exists, with its sources

| Item | Status | Source |
|---|---|---|
| GitHub Releases of the repository | **Established:** none | `gh release list -R sonixz/pocket-brain` is empty (2026-12-18) |
| RC6 portal core `lib/pb_portal` | **Established:** host-tested C++, on branch `am/pocket-brain-rc6-portail-esp32-loop-016` only, not on `main` and not in this branch | `git diff --stat origin/main...origin/am/pocket-brain-rc6-portail-esp32-loop-016` |
| RC6 portal page `lib/pb_portal/web/portal.html` | **Established:** tested in headless Chromium against `pbsim` | same branch, `docs/web-portal.md` §8 |
| Portal in the firmware | **Missing:** `firmware/build.sh` copies `pb_core pb_mcp pb_memory pb_tls pb_ui`, not `pb_portal`; no file under `firmware/` names the portal | `firmware/build.sh` line 34 on that branch; `docs/web-portal.md`: « Nothing here runs on the reader yet » |
| RC5 release folder | **Established:** built by CI for each pull request, uploaded as a workflow artifact, never published | CI run 50219347667 (PR #16), artifact `pocket-brain-x4pro-rc5-9756c29…` |
| RC5 image | **Established:** 5 738 624 bytes, SHA-256 `38d2d568…6cac26`, the same bytes as the RC5 checked on 2026-12-17 (`docs/firmware-releases.md` §3) | the artifact's `SHA256SUMS` and `build-info.json`, verified by `python -m pocket_hub verify-release` (2026-12-18) |
| Reproducible build | **Established** for RC5: a CI build of a later commit gives the same image bytes; the `release-draft` workflow also checks a second build in another folder | the digest above; `.github/workflows/release-draft.yml` |

## 3. Why RC6 cannot be installed today

An installable release, for Pocket Hub, is a folder made by `firmware/release.sh`. It holds:

- `firmware.bin`, an ESP32-S3 app image for 0x10000, at most 6 553 600 bytes;
- its manifest `pocket-brain-firmware/1`;
- `SHA256SUMS`.

The Hub verifies all three (`docs/firmware-releases.md`). For RC6 none of this exists: there is no firmware that contains the portal, so there is nothing to build, size, hash or verify.

The Hub's guards make it impossible to present the simulator as installable:

- The Hub only offers a release it verified itself: the manifest, the SHA-256 of the image, the image's own header saying ESP32-S3, and every X4 Pro compatibility check.
- The simulator `pbsim` is a Linux program, not an ESP32-S3 image: its header would fail the `image_chip` check, and it has no manifest.
- In the pictures and browser tests of the Hub, made-up releases are named `made-up-rc` with version `0.0.1-test`, never `rc6` (`hub/tests/test_browser.py`, `MADE_UP`).

## 4. The steps missing before an RC6 release folder exists

In order. Steps 1 to 4 belong to the portal stream; steps 5 to 8 are shared with the Hub stream and need the owner. None is done.

1. **Firmware integration of the portal**, as `docs/web-portal.md` §6 lists it (portal branch):
   - copy `lib/pb_portal` in `firmware/build.sh`;
   - routing in `PocketBrainService`, with `max_req_hdr_len` raised;
   - the Web portal screen and its QR code;
   - `NoteIndexer`, `.tmp` recovery, `NoteRemover`;
   - the page in flash with its policy hashes.
2. **Version bump** in `lib/pb_mcp/include/pb/mcp/server.hpp` (RC5 is 0.6.0), so the manifest's version differs from RC5's.
3. **A clean firmware build in CI**: the size gate (at most 6 553 600 bytes; RC5 leaves 814 976 bytes), the image header, and the reproducibility check.
4. **Measurements on the reader** that `docs/web-portal.md` §6.7 asks for (RAM during a write, request times, browsers). Each one needs the owner's go.
5. **The release folder**: `PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6` on a clean commit. The manifest gets `upgrade_from: ["rc5"]` and, since Loop 021, a `provenance` block (section 5).
6. **The owner merges** the portal work and the Hub work to `main` (their decision, for each pull request).
7. **The owner runs `release-draft`** for `rc6` from `main`, reads the draft, and **publishes it by hand** (D-066). Until then, a local build reaches the Hub with `python -m pocket_hub import-release`.
8. **The real install**, through the four phases of D-063:
   - identify (done once on 2026-12-17);
   - a real backup;
   - the write;
   - checking the result.

   Each phase needs the owner's go for that exact action. The Hub's page does none of it today: its installs are simulated (section 6).

## 5. The manifest, made reproducible and traceable (Loop 021)

A manifest made by `release.sh` now carries an optional `provenance` block. It holds what someone needs to rebuild the same bytes, beside the two commits that were already required:

```json
"provenance": {
  "freeink_sdk_commit": "<40 hex>",
  "source_date_epoch": 1797465600,
  "platformio_core": "6.2.0",
  "built_by": "release.sh"
}
```

- `built_by` is `release.sh` for a build by hand, and `release-draft` for the workflow (`PB_RELEASE_BUILT_BY`).
- **When present, every field is required and checked;** an unknown field refuses the manifest. **When absent** (older manifests), the manifest still reads.
- **Partition layout:** checked from the owner's own backup, never trusted from the manifest. The reader keeps its own partition table (D-016). So the update assistant reads it from the backup it requires, with `dump.check_backup`. It checks:
  - the table and its MD5;
  - an app partition at 0x10000, the one otadata makes the reader start;
  - an ESP32-S3 image in it;
  - room in that slot for the new image.
- **Checked on 2026-12-18** on the CI's RC5 folder, in a scratch copy:
  - the manifest was rebuilt from its `build-info.json`, with provenance `f588436…`, epoch 1797465600, PlatformIO 6.2.0, `release.sh`;
  - `verify-release` passed all eight checks.
  - The update assistant, on the simulated reader that runs RC5, refused `rc5 → rc5`, as it must:
    - `upgrade_path`: rc5 is not in RC5's own `upgrade_from`;
    - `not_same`: the reader already runs it.

## 6. What Pocket Hub does with a release today (Loop 021)

The Firmware page's update assistant runs the whole path, in simulation:

1. A verified release on this computer.
2. A backup the Hub took itself. It must be:
   - kept read-only;
   - less than 24 hours old;
   - passing every check, the partition checks above included.

   Without one, the assistant names the three failed checks and offers « Take a backup first ».
3. Twelve prechecks in a fixed order. When all pass, a `flash_app` plan that names the backup's SHA-256, and its phrase.
4. A job with four stages:
   - check the image and the backup again;
   - flash id;
   - write at 0x10000;
   - verify and restart.

   It runs through the real `EsptoolExecutor` with `SimulatedEsptool`: no program is started, no port is opened, nothing is written anywhere.
5. Every failure has its own words: unplugged during the write, a verify that does not match, another flash chip, an image changed on disk.

The design is in D-068.

## 7. For the portal stream (agent B)

This file is the coordination note. Nothing was started in that stream, and none of its files was changed. What the Hub needs from an RC6 build:

- a `firmware/release.sh rc6` folder from a clean commit, with `PB_RELEASE_UPGRADE_FROM=rc5`;
- the image under 6 553 600 bytes;
- the portal's own version string in the image's app description (the Hub shows it);
- nothing else: the manifest, `SHA256SUMS` and provenance are made by `release.sh`.

The Hub does not depend on the portal's code, and the portal does not depend on the Hub's.

## 8. Loop 023: the RC6 artifacts in Pocket Hub (Hub stream, 2026-12-18)

Built on the head of draft pull request #18 (`0c1523c`), on the branch `am/pocket-brain-hub-rc6-integration`. Agent B's worktree and branches were only read.

**Checked first (Established):**

- `loops/022-report.json` is a valid `loop0.report/1` with no warning. It names no blocker and lists D-051 to D-056 as proposed or assumed. **None is treated as confirmed here.**
- CI run 50347416652 (on `0c1523c`) is green in its six jobs. Its artifact `pocket-brain-x4pro-rc6-5e56f50…` was downloaded:
  - `SHA256SUMS`: 5 of 5 files OK;
  - `firmware.bin`: 5 842 992 bytes, SHA-256 `928d8908938c22b7c1136427d6cb0ff5cc0d9f4bc1154a89772dc4f56770ac07`;
  - `firmware.elf`: `e825bb3f…16d60e`, the digest the report gives.
- The firmware job's log shows two builds in two folders with the same image digest. Agent B's two builds on another computer give it too.
- `verify-release`: 8 of 8 X4 Pro checks pass. `import-release` keeps the folder.
- `release-manifest --tag rc6 --version 0.7.0 --upgrade-from rc5 --built-by release.sh`, run again on the CI files, writes a manifest **byte for byte equal** to CI's.

**Refused (Established):** 16 copies of the real folder, each changed in one way, went through `verify-release` and `import-release`. The control was kept. Each of these was refused:

- a flipped bit;
- a flipped bit with `SHA256SUMS` recomputed;
- offset `0x0`;
- chip `esp32c3`;
- flash 4 MB;
- an image larger than the slot;
- a full-flash install method;
- the bootloader no longer kept;
- an unknown `built_by`;
- a malformed commit;
- format version 2;
- `firmware.bin` missing;
- `SHA256SUMS` missing;
- an image header for another chip.

**One gap, fixed:** an unknown field (`"flash_bootloader": true`) used to be ignored. It is now refused at every level of the manifest (D-069).

**The whole path, in simulation (Established):** with the real RC6 folder, on WSL and on native Windows (`tests/test_rollback_flow.py`, `RealReleaseFolderTests`, and the page in Chromium in French on Windows):

1. Without a backup, the install has no plan: 3 checks fail.
2. A backup is taken: simulated, kept read-only.
3. The install rc5 → rc6 passes 12 of 12 checks and runs, in simulation.
4. The rollback passes 7 of 7 checks; its plan writes the backup from `0x0` and it runs, in simulation.

Afterwards, the RC6 image in the Hub's folder is unchanged and no real backup folder exists.

**Not done (Missing):**

- Anything on a reader: no backup, install or rollback was real.
- A real rollback in the Hub: the executor still refuses `restore`; it stays `docs/flash-procedure.md` §4b (D-069).
- Recognising RC6 from a backup's app description (the ELF digest, D-055): not read by the Hub yet.
- D-051 to D-056 are decided by the owner, not by this stream.
