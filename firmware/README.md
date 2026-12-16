# Pocket Brain firmware for the Xteink X4 Pro

This folder turns a pinned [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) commit into the Pocket Brain firmware. CrossPoint keeps every feature: screen, buttons, EPUB reading, Wi-Fi file transfer, Calibre, OPDS. Pocket Brain adds one row to the **File Transfer** menu.

> **Never uploaded by this project's tools.** `build.sh` only compiles. Flashing the X4 Pro needs a backup check, a written procedure and the owner's separate, explicit authorisation (see [docs/x4pro-flash-map.md](../docs/x4pro-flash-map.md)).

## What is here

| Path | What it is |
|---|---|
| `crosspoint.lock` | The pinned CrossPoint commit, FreeInk SDK commit and the app size limit |
| `scripts/fetch-crosspoint.sh` | Fetches CrossPoint at the pinned commit and refuses any other commit |
| `patches/` | The only changes to CrossPoint files: the menu row, its dispatch, English and French strings |
| `scripts/check-patches.sh` | Fails if a patch touches any other CrossPoint file |
| `overlay/` | New files added to the CrossPoint tree: `PocketBrainActivity` (the screen) and `HalNoteStore` (notes on the microSD card) |
| `build.sh` | Fetch → check → patch → overlay → copy `lib/pb_core`, `lib/pb_mcp`, `lib/pb_memory` → `pio run -e x4pro` → size gate → SHA-256 |

## Build

```sh
pip install platformio            # once, in a virtual environment
firmware/build.sh                 # work tree in build/crosspoint
firmware/build.sh /path/to/work   # or any folder (a Linux path is much faster than /mnt/c under WSL)
```

The first build downloads the ESP32-S3 toolchain and CrossPoint's libraries (about 7 minutes). Later builds take about 4 minutes. The result is `<work>/.pio/build/x4pro/firmware.bin`. The script prints its size and SHA-256 and fails when the image does not fit the 0x640000-byte app slot.

## What the Pocket Brain screen does today

File Transfer → **Pocket Brain**. The screen indexes the Markdown notes in the PARA folders at the card root (`Inbox`, `Projects`, `Areas`, `Resources`, `Archives`). It then shows:

- how many notes it indexed and skipped;
- how many words are in the index and how long indexing took;
- free internal RAM and free PSRAM.

**Confirm** re-indexes. **Back** returns to the menu.

The agent server (MCP over HTTPS, pairing, tokens) is **not compiled in yet**. It arrives with TLS (Loop 004), so that no token ever travels in clear on the network.

## Licence

- **The firmware binary is distributed under the GNU GPL version 3** ([LICENSE](LICENSE)). The reason is not CrossPoint, which is MIT: it is wolfSSL 5.7.2, which CrossPoint links and which is GPL-2.0-or-later.
- **The files in `overlay/` and `patches/` are GPL-3.0-or-later**, as parts of the combined firmware.
- **The Pocket Brain libraries in `lib/` stay MIT**, like the rest of this repository. MIT code may be linked into a GPL binary.
- Every binary release ships with its complete corresponding source: this repository at the release commit, plus the pinned CrossPoint and FreeInk SDK commits. See [docs/third-party-licenses.md](../docs/third-party-licenses.md).

## Moving to a newer CrossPoint

This is a deliberate step, never automatic:

1. Change both commits in `crosspoint.lock`.
2. Run `firmware/build.sh`. If a patch no longer applies, regenerate it from a patched tree with `git diff`.
3. Run every check again and record the new size in the loop report.
