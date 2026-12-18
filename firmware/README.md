# Pocket Brain firmware for the Xteink X4 Pro

This folder turns a pinned [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) commit into the Pocket Brain firmware. CrossPoint keeps every feature: screen, buttons, EPUB reading, Wi-Fi file transfer, Calibre, OPDS. Pocket Brain adds one row to the **File Transfer** menu. Since RC6 (firmware 0.7.0, Loop 022) that screen also opens the **web portal** for the owner's browser; the audit of that build is in [docs/rc6-firmware.md](../docs/rc6-firmware.md).

> **Never uploaded by this project's tools.** `build.sh` only compiles. Flashing the X4 Pro needs a backup check, a written procedure and the owner's separate, explicit authorisation (see [docs/x4pro-flash-map.md](../docs/x4pro-flash-map.md)).

## What is here

| Path | What it is |
|---|---|
| `crosspoint.lock` | The pinned CrossPoint commit, FreeInk SDK commit and the app size limit |
| `scripts/fetch-crosspoint.sh` | Fetches CrossPoint at the pinned commit and refuses any other commit |
| `patches/` | The only changes to CrossPoint files: the menu row, its dispatch, English and French strings |
| `scripts/check-patches.sh` | Fails if a patch touches any other CrossPoint file |
| `overlay/` | New files added to the CrossPoint tree: `PocketBrainActivity` (the screen, with its Web portal state), `PocketCheckInActivity` (Pocket Habit), `PocketBrainService` (the HTTPS server and its two doors) and `HalNoteStore` (notes on the microSD card) |
| `build.sh` | Fetch → check → patch → overlay → copy `lib/pb_core`, `lib/pb_mcp`, `lib/pb_memory`, `lib/pb_tls`, `lib/pb_ui`, `lib/pb_portal` → embed the portal's page → `pio run -e x4pro` → size gate → SHA-256 |
| `release.sh` | `build.sh`, then the release folder: image, ELF, source bundle, `build-info.json`, the manifest `pocket-brain-firmware/1` made and checked by Pocket Hub, `SHA256SUMS` ([docs/firmware-releases.md](../docs/firmware-releases.md)) |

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
3. **Ready.** The agent server runs at `https://pocketbrain.local:8765/mcp` (mDNS `_pocketbrain._tcp`). The screen shows the address, the IP, the start of the certificate pin, the notes indexed, the paired agents, the automatic stop (RC6) and free memory.
   - **Confirm**: pair an agent.
   - **Right**: the agent list.
   - **Left**: the web portal (RC6).
   - **Back**: exit (the server stops and Wi-Fi turns off).
   - On a touch board a tap opens a menu with the same three choices, and **Automatic stop** (RC6, D-054).
4. **Pairing.** A code and a QR code. The QR text holds the host, port, code, pin and IP; on the computer, `tools/pb-pair.sh '<QR text>'` does the rest. When the agent asks, the screen shows its name and permission.
   - **Confirm**: approve.
   - **Back**: deny.
5. **Agents.** Left and Right select an agent. Confirm twice revokes it.
6. **Web portal** (RC6, D-053). The same server answers the owner's browser under `/portal`. The screen shows a one-time code in large type, the address, and a QR code of the address with the code after `#`. The code works once, for two minutes. Once a browser is signed in, the screen says so and shows the minutes left before the idle stop.
   - Under the QR code, the certificate's SHA-256 fingerprint in groups of four characters (D-041): the same value the browser shows in its certificate viewer behind the warning, for those who want to compare before they accept it.
   - **Confirm**: a new code.
   - **Right**: disconnect the browser.
   - **Back**: the Ready screen. Leaving the portal's screen ends it: the code stops working and a browser that is signed in is signed out (D-042).
   - On a touch board a tap opens a menu: New code, Disconnect, Back.

**The server stops by itself** (RC6, D-054): after a quiet time without a key press, a signed-in browser request or an agent call with a valid token, the screen closes as if the owner had left it. RC5 had no such limit.

- **The quiet time is the owner's setting**: 15 minutes unless he chooses 30 minutes, 1 hour, 2 hours or none in the Ready menu, « Automatic stop ». « None » is RC5's rule: the server runs until he leaves the screen.
- It is kept in NVS (namespace `pocketbrain`, key `idle_min`), read when the screen opens, and applied at once when changed. Nothing stored, or a value that is not offered: 15 minutes. RC5 does not read that key.
- Only the screen changes it. Neither `/mcp` nor `/portal` has a request for it.
- A browser's session ends after its own 15 quiet minutes whatever the setting says (D-042).
- **For an agent:** a server that no longer answers has stopped. The owner opens Pocket Brain again and the agent's token works as before; nobody pairs again. The server says so itself in the `instructions` of `initialize`, with the time of the moment. More in [docs/rc6-firmware.md](../docs/rc6-firmware.md) §6.1.
- On a board with keys there is no menu, so the setting cannot be reached there; no such board is built today.

**The page is inside the image** (D-052): `build.sh` embeds `lib/pb_portal/web/portal.html.gz`, after checking that it unpacks to `portal.html` byte for byte, together with the two hashes the page's policy names. After changing the page run `make portal-gzip` and commit both files; the build refuses a page whose gzip file is stale.

**Build without the trash**: `PLATFORMIO_BUILD_FLAGS=-DPB_PORTAL_TRASH=0 firmware/build.sh <work>` makes a portal that cannot remove a note (D-049 is still a proposal). That image has another SHA-256 and is not the release.

CrossPoint's own file-transfer web server (plain HTTP, no login) is not started from this screen.

**What of the overlay is tested on a computer.** Only `HalNoteStore.cpp`: `make test` compiles it against a stand-in for the card (`test/host/fake_hal`) that can be full and can cut the power at every step of a write (`test/host/test_hal_note_store.cpp`). The screens and `PocketBrainService` are compiled for the reader and read, never run: the libraries they call have their own tests, their wiring has none.

**RC5 runs on the owner's reader since 2026-12-17. RC6 is compiled and checked on a computer, and was never run on a reader.** Installing it needs the owner's separate authorisation for each step (see [docs/x4pro-update-procedure.md](../docs/x4pro-update-procedure.md)).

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
