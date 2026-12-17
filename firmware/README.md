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
| `build.sh` | Fetch → check → patch → overlay → copy `lib/pb_core`, `lib/pb_mcp`, `lib/pb_memory`, `lib/pb_tls`, `lib/pb_ui` → `pio run -e x4pro` → size gate → SHA-256 |

## Build

```sh
pip install platformio            # once, in a virtual environment
firmware/build.sh                 # work tree in build/crosspoint
firmware/build.sh /path/to/work   # or any folder (a Linux path is much faster than /mnt/c under WSL)
```

The first build downloads the ESP32-S3 toolchain and CrossPoint's libraries (about 7 minutes). Later builds take about 4 minutes. The result is `<work>/.pio/build/x4pro/firmware.bin`. The script prints its size and SHA-256 and fails when the image does not fit the 0x640000-byte app slot.

## What the Pocket Brain screen does

File Transfer → **Pocket Brain**:

1. **Preparing.** The first time, the device makes its own TLS key and certificate and keeps them in NVS (namespace `pocketbrain`). It then indexes the Markdown notes in the PARA folders at the card root (`Inbox`, `Projects`, `Areas`, `Resources`, `Archives`).
2. **Wi-Fi.** CrossPoint's own Wi-Fi screen.
3. **Ready.** The agent server runs at `https://pocketbrain.local:8765/mcp` (mDNS `_pocketbrain._tcp`). The screen shows the address, the IP, the start of the certificate pin, the notes indexed, the paired agents and free memory.
   - **Confirm**: pair an agent.
   - **Right**: the agent list.
   - **Back**: exit (the server stops and Wi-Fi turns off).
4. **Pairing.** A code and a QR code. The QR text holds the host, port, code, pin and IP; on the computer, `tools/pb-pair.sh '<QR text>'` does the rest. When the agent asks, the screen shows its name and permission.
   - **Confirm**: approve.
   - **Back**: deny.
5. **Agents.** Left and Right select an agent. Confirm twice revokes it.

CrossPoint's own file-transfer web server (plain HTTP, no login) is not started from this screen.

**Compiled, never run on a device.** The first run on the X4 Pro needs the owner's separate authorisation (see [docs/x4pro-flash-map.md](../docs/x4pro-flash-map.md)).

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
