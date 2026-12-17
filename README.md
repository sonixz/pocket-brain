# Pocket Brain

**A pocket Second Brain on an e-ink reader.** Pocket Brain is an open-source firmware project for the Xteink X4 Pro e-ink reader (ESP32-S3), built on top of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader). Your notes live as plain Markdown files on the microSD card, organised with the PARA method (Projects, Areas, Resources, Archives, plus an Inbox). The device stays local-first: no cloud and no AI model on board. Your coding agents reach it through the Model Context Protocol (MCP) over your local Wi-Fi, each with its own revocable token that you approve on the device.

> **Status: pre-alpha, release candidate 1 (Loop 005).** The MCP service runs and is tested on a computer, in a device simulator, over pinned HTTPS. The X4 Pro firmware builds reproducibly as RC1 ([docs/release-candidate.md](docs/release-candidate.md)). It has never been uploaded or run on a device.
> **Nothing in this repository flashes, unlocks or modifies a device.** Read [docs/backup-and-recovery.md](docs/backup-and-recovery.md) before you ever try.

## What it will do

| Module | What it does | Planned loop |
|---|---|---|
| Notebook memory | Search, read and list your notes from an agent; search runs on the device (BM25) | Built (003) |
| MCP over Wi-Fi (V1) | MCP server over HTTPS with the certificate pinned in the pairing QR code, mDNS discovery, per-agent tokens with read or read+write permission, pairing confirmed on the device | Built: host (002–004), device compiled (004), not yet run |
| Pocket Brain inside CrossPoint | A Pocket Brain row in File Transfer; every CrossPoint feature kept | Builds with the pairing screen (004); never run |
| Remote access | OpenAI Secure MCP Tunnel: official client on your computer first, native client on the device later | Study and prototype (002), 004+ |
| Semantic notebook (V2) | Compact index on the microSD; embeddings and PARA classification through a remote API | Later |

See [ROADMAP.md](ROADMAP.md).

## What works today

- `lib/pb_core`: a portable C++17 core with the PARA place model, a path guard that rejects path traversal and names that would break on FAT cards, and a bounded front-matter parser.
- `pbcard`: a read-only command-line tool that checks a card folder before it goes into the device.
- `lib/pb_mcp`: the MCP service: per-agent tokens (stored as hashes), device-confirmed pairing, MCP 2026-07-28 and 2025-11-25, HTTP routing, and two tools (`pb_list_places`, `pb_capture_note`).
- `lib/pb_tls`: the device identity for HTTPS: its own key, a self-signed certificate and the pin agents check. `tools/pb-pair.sh` pairs an agent in one command.
- `lib/pb_memory`: the notebook memory: a bounded BM25 search over your notes, and the tools `pb_memory_search`, `pb_read_note` and `pb_list_notes`.
- `lib/pb_ui`: the Pocket Habit screens for the reader, as plain C++ that also runs on a computer: the Today page, one-tap logging with Undo, routines, timed sessions and trends ([docs/pocket-habit.md](docs/pocket-habit.md)). Built into the RC5 firmware, which is **not installed yet**.
- `pbshots`: draws every one of those screens to an image, with the reader's fonts and made-up data ([tools/pbshots/README.md](tools/pbshots/README.md)).
- `pbmock`: the next Pocket Habit screens as a clickable page. Open `tools/pbmock/index.html` in a browser. It is a design mockup with example data ([docs/pocket-habit-ui.md](docs/pocket-habit-ui.md)).
- `pbsim`: the device on your computer. It indexes a card folder, serves MCP over HTTP on 127.0.0.1, and your terminal plays the device's screen and buttons.
- `firmware/`: the X4 Pro firmware, built from a pinned CrossPoint commit plus three small patches and a Pocket Brain screen ([firmware/README.md](firmware/README.md)). It only builds. **Do not upload it.**

## Prerequisites

- Linux, macOS or WSL 2 with `g++` (C++17) and `make`.
- Optional: `clang-format` 19 for formatting, and [PlatformIO Core](https://docs.platformio.org/) to build the firmware skeleton.

## Build and test

```sh
make test          # builds with sanitizers, runs the core, MCP and memory unit tests and pbcard checks
make e2e           # starts pbsim and drives it over pinned HTTPS like a coding agent
make tidy          # static analysis (clang-tidy 19)
make bench         # index time and heap for 1 000 synthetic notes
python3 -I tools/flashimg/flashimg.py check-app <backup.bin> <firmware.bin>   # offline, read-only
make lint          # strict compile, all warnings are errors
make format-check  # clang-format check (make format to fix)
make scan          # public-safety scan: secrets and hardware identifiers
```

## Check a card folder

```sh
make
./build/host/pbcard init-help                       # expected layout
./build/host/pbcard check /path/to/your/card        # reports notes the device would refuse
```

`pbcard` only reads. It reports missing PARA folders, unsafe paths, notes over 256 KB and broken front matter.

## Try the MCP server in the simulator

```sh
make sim                                   # pbsim on https://localhost:8765/mcp
```

pbsim speaks HTTPS only, with its own self-signed certificate. It prints the certificate pin when it starts. In the pbsim terminal type `pair`: it prints a code and the QR payload (the device shows the same text as a QR code). From another terminal, pair your agent in one command, using the QR payload:

```sh
tools/pb-pair.sh 'pocketbrain://pair?host=localhost&port=8765&code=<CODE>&pin=<PIN>'
```

Type `approve` in pbsim. `pb-pair` then saves the token in `~/.config/pocket-brain/localhost.token` (mode 600) and the certificate next to it. It prints the command that adds Pocket Brain to Claude Code. Add `--write` to ask for write permission. `tokens` in pbsim lists paired agents and `revoke <id>` removes one.

pbsim reads the notes in `build/pbsim/card` (put a few `.md` files in `Projects/` or `Areas/` before `make sim`). Ask what you know about something:

```sh
curl -s -k --pinnedpubkey 'sha256//<PIN printed by pbsim>' \
  -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
  -H "Authorization: Bearer $(cat ~/.config/pocket-brain/localhost.token)" \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"pb_memory_search","arguments":{"query":"e-ink reader"}}}' \
  https://localhost:8765/mcp
```

`-k` only skips the certificate-authority check. `--pinnedpubkey` still refuses any certificate that is not the device's. The answer lists the best notes first, with their path and a short excerpt. `pb_read_note` returns one note and `pb_list_notes` lists them. See [test/e2e/pbsim_e2e.sh](test/e2e/pbsim_e2e.sh) for every request.

## Build the firmware (no upload)

```sh
firmware/build.sh        # CrossPoint + Pocket Brain for the X4 Pro (about 7 minutes the first time)
firmware/release.sh rc1  # the same, plus ELF, build info, GPLv3 source bundle and SHA256SUMS in build/release/
pio run -e x4pro         # the small standalone skeleton
```

The build is reproducible: the same sources give the same `firmware.bin` bytes on any machine.

Do **not** run `pio run -t upload`, `esptool` or a serial monitor against your reader. The firmware has never run on a device, and a restore path must be tested first. See [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) (GO/NO-GO), [docs/flash-procedure.md](docs/flash-procedure.md) and [docs/backup-and-recovery.md](docs/backup-and-recovery.md).

## Gateway

Pocket Brain never opens a public inbound port. Remote access, when you want it, goes through an outbound-only tunnel client (OpenAI Secure MCP Tunnel). Each user configures their own keys and permissions, and none of that lives in this repository. Study: [docs/secure-mcp-tunnel-study.md](docs/secure-mcp-tunnel-study.md).

## Documents

[VISION](VISION.md) · [PRODUCT](PRODUCT.md) · [ARCHITECTURE](ARCHITECTURE.md) · [INFRASTRUCTURE](INFRASTRUCTURE.md) · [DECISIONS](DECISIONS.md) · [STATUS](STATUS.md) · [BACKLOG](BACKLOG.md) · [SECURITY](SECURITY.md) · [CONTRIBUTING](CONTRIBUTING.md) · [Third-party licenses](docs/third-party-licenses.md) · [Devlog](devlog/index.html) · [How we work: LOOP.md](LOOP.md)

## License

Original Pocket Brain code is released under the [MIT License](LICENSE). It vendors ArduinoJson (MIT) for host builds. The `firmware/` folder holds three small patches to CrossPoint Reader and new firmware files: these are GPL-3.0-or-later ([firmware/LICENSE](firmware/LICENSE)). CrossPoint itself is fetched at build time and is not stored here. The firmware binary links wolfSSL and is therefore distributed under the GPLv3 as a whole. See [docs/crosspoint-integration.md](docs/crosspoint-integration.md) and [docs/third-party-licenses.md](docs/third-party-licenses.md).

Pocket Brain is an independent project. It is not affiliated with Xteink, Espressif or the CrossPoint Reader project.
