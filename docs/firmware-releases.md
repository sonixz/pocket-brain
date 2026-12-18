# Firmware releases: the files, the manifest, and how Pocket Hub checks them

Loop 018 (2026-12-17). Status of each part:

- **Established** (built and tested): the manifest format, `release.sh` writing it, and the Hub's checks.
- **Proposed** (not done, needs the owner's approval): publishing a GitHub Release.

No GitHub Release exists for this repository today (`gh release list` is empty).

## 1. What a release is

A release is the folder `firmware/release.sh <tag>` makes under `build/release/pocket-brain-x4pro-<tag>/`:

| File | Who needs it | Notes |
|---|---|---|
| `firmware.bin` | the reader | The app image, the only file ever written to a reader, at 0x10000 |
| `pocket-brain-firmware.json` | Pocket Hub | The manifest, format `pocket-brain-firmware/1` (section 2) |
| `SHA256SUMS` | everyone | `sha256sum -c SHA256SUMS`; covers every other file, the manifest included |
| `build-info.json` | people | Commits, tool versions, sizes; the manifest takes its commits from here |
| `firmware.elf` | developers | Symbols, for debugging and LGPL relinking |
| `pocket-brain-x4pro-<tag>-source.tar.gz` | GPL | The corresponding source |

The Hub downloads only three of them: the manifest, `SHA256SUMS` and `firmware.bin`.

## 2. The manifest, `pocket-brain-firmware/1`

```json
{
  "format": "pocket-brain-firmware/1",
  "tag": "rc6",
  "version": "0.7.0",
  "channel": "rc",
  "name": "pocket-brain-x4pro-rc6",
  "pocket_brain_commit": "<40 hex>",
  "crosspoint_commit": "<40 hex>",
  "image": { "file": "firmware.bin", "bytes": 5800000, "sha256": "<64 hex>", "offset": "0x10000" },
  "hardware": { "board": "xteink-x4pro", "chip": "esp32s3", "flash_bytes": 16777216,
                "app_offset": "0x10000", "app_max_bytes": 6553600 },
  "install": { "method": "app-only", "keeps": ["bootloader", "partition-table", "nvs", "otadata", "littlefs"] },
  "upgrade_from": ["rc5"],
  "files": [ { "name": "firmware.bin", "bytes": 5800000, "sha256": "<64 hex>" } ],
  "provenance": { "freeink_sdk_commit": "<40 hex>", "source_date_epoch": 1797465600,
                  "platformio_core": "6.2.0", "built_by": "release.sh" }
}
```

`provenance` (since Loop 021, D-068) is optional, so older manifests still read. When it is present, all four fields are required and checked, and nothing else may be in it. `built_by` is `release.sh` or `release-draft`. With the two commits, it is what someone needs to rebuild the same bytes. The partition layout is not in the manifest: the Hub reads it from the owner's own backup ([docs/rc6-readiness.md](rc6-readiness.md) §5).

The manifest is read strictly (`hub/pocket_hub/firmware.py`, `parse_manifest`):

- **Refused:** an unknown format, a missing field, or a field of the wrong form.
- **Required:** `files` lists `firmware.bin` with the same size and digest as `image`.
- **Required:** `image.offset` equals `hardware.app_offset`.

**Compatible with the X4 Pro** means all of these pass, every one reported, none skipped:

| Check | Expected |
|---|---|
| board | `xteink-x4pro` |
| chip | `esp32s3`, in the manifest **and** in the image's own header (chip id 9) |
| flash | 16 777 216 bytes |
| offset | 0x10000 |
| fits | at most 6 553 600 bytes, the Hub's own limit. A manifest that claims a larger slot does not widen it. |
| method | `app-only` |
| keeps | bootloader, partition table, NVS and otadata are not written |

`upgrade_from` names the releases this one may replace. The update assistant refuses any other starting point.

## 3. Making one

`firmware/release.sh` runs `python -m pocket_hub release-manifest` (Python standard library only) after `build-info.json` is written. Then it writes `SHA256SUMS` over every file, the manifest included, and runs `python -m pocket_hub verify-release` on the folder.

- **Dirty trial** (`PB_RELEASE_ALLOW_DIRTY=1`): it gets no manifest.
- **Version:** `PB_RELEASE_VERSION`. The default is the version in `lib/pb_mcp/include/pb/mcp/server.hpp`.
- **Starting points:** `PB_RELEASE_UPGRADE_FROM`, separated by spaces.

CI runs this for `rc6`, with `PB_RELEASE_UPGRADE_FROM=rc5`, since Loop 022 (it ran it for `rc5` over `rc4` before), and uploads the folder as a **workflow artifact**, never as a GitHub Release. What the RC6 folder holds and how it was checked is in [rc6-firmware.md](rc6-firmware.md) §7.

**Checked on 2026-12-17** against the real RC5 folder, in a scratch copy:

| Item | Result |
|---|---|
| Image | 5 738 624 bytes, SHA-256 `38d2d568…6cac26` |
| Image header | ESP32-S3, IDF v5.5.5 |
| Checks | all 8 pass |
| `import-release` | kept the release |

## 4. Publishing one (the workflow is built, D-066; publishing is the owner's click each time)

Pocket Hub lists only **published** releases: a draft is invisible without an account, and the Hub uses none. The proposed path:

1. The owner merges the release commit to `main` and approves a tag `rcN` on it.
2. The owner starts the `workflow_dispatch` workflow `.github/workflows/release-draft.yml` (built in Loop 019, usable once it is on `main`), which:
   - builds with `release.sh`;
   - checks that the image is the same as the CI artifact of that commit (reproducible build);
   - creates a **draft pre-release** with the six files attached.
3. The owner reads the draft: notes, digests, and the manifest's `upgrade_from`.
4. The owner publishes it by hand. Nothing in the Hub or in CI publishes.

Until then, a local build reaches the Hub with `python -m pocket_hub import-release build/release/pocket-brain-x4pro-rcN`. It is labelled « local build ».

## 5. How the Hub uses a release

| Action | What happens |
|---|---|
| List | `GET https://api.github.com/repos/sonixz/pocket-brain/releases`, on demand, kept 5 minutes. For each release it reads only the manifest (64 KB at most) and shows every check. |
| Download | The manifest, `SHA256SUMS` and `firmware.bin` (6 553 600 bytes at most), into a staging folder in the Hub's data folder: `%LOCALAPPDATA%\PocketHub\firmware` or `~/.local/share/pocket-hub/firmware`. Then `verify_folder` checks the size, the SHA-256 against the manifest and against `SHA256SUMS`, the image header and compatibility. A failure deletes the staging folder; only a verified release is renamed into place. |
| Network limits | HTTPS only, to GitHub's hosts only (redirects included), GET only, no token. `hub/tests/test_safety.py` keeps every network import inside `releases.py`. |
| Plans | With the catalogue on, a `flash_app` plan names only an image the Hub verified (refusal `image_not_verified`). The digest is recomputed every time the list is shown, so a file changed on disk is seen. |
