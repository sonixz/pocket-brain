# Pocket Brain

**A pocket Second Brain on an e-ink reader.** Pocket Brain is an open-source firmware project for ESP32-based e-ink readers (first target: an Xteink reader). Your notes live as plain Markdown files on the microSD card, organised with the PARA method (Projects, Areas, Resources, Archives, plus an Inbox). The device stays local-first: no cloud and no AI model on board. Your AI assistant reaches it through the Model Context Protocol (MCP), over USB or over your local Wi-Fi.

> **Status: pre-alpha (Loop 001).** There is no usable firmware yet. This repository contains the project foundation, a host-tested C++ core and a hardware audit.
> **Nothing in this repository flashes, unlocks or modifies a device.** Read [docs/backup-and-recovery.md](docs/backup-and-recovery.md) before you ever try.

## What it will do

| Module | What it does | Planned loop |
|---|---|---|
| Notes (core) | PARA folders, Markdown notes with front matter, search, on the microSD card | 002 |
| E-ink UI | Browse places, read and capture notes on the device | 002 |
| MCP over USB | A small host bridge turns the USB serial link into an MCP stdio server | 003 |
| MCP over Wi-Fi | MCP over HTTP on the local network (LAN or device access point), read-only by default | 004 |
| Gateway | Optional: reach the device from a remote AI client through a private tunnel on your own computer ([MCP Tunnel Manager](#gateway)), with no inbound public port | 004+ |
| Reader | Simple EPUB reading and Calibre import, DRM-free books only | 005 |
| BLE keyboard | Optional typing with a Bluetooth keyboard | 006 |

See [ROADMAP.md](ROADMAP.md).

## What works today

- `lib/pb_core`: a portable C++17 core with the PARA place model, a path guard that rejects path traversal and names that would break on FAT cards, and a bounded front-matter parser.
- `pbcard`: a read-only command-line tool that checks a card folder before it goes into the device.
- A PlatformIO firmware skeleton that only builds. Do not upload it.

## Prerequisites

- Linux, macOS or WSL 2 with `g++` (C++17) and `make`.
- Optional: `clang-format` 19 for formatting, and [PlatformIO Core](https://docs.platformio.org/) to build the firmware skeleton.

## Build and test

```sh
make test          # builds the core with sanitizers, runs the unit tests and pbcard checks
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

## Build the firmware skeleton (no upload)

```sh
pio run -e esp32c3     # or -e esp32s3
```

Do **not** run `pio run -t upload`, `esptool` or a serial monitor against your reader yet: the target model and its protections are still unknown, and some readers are vendor-locked. See [docs/hardware-audit.md](docs/hardware-audit.md).

## Gateway

Pocket Brain never opens a public inbound port. Remote access, when you want it, goes through a tunnel client that you run on your own computer. It forwards to the device on your LAN or over USB. Each user configures their own keys and permissions, and none of that lives in this repository. Design notes: [ARCHITECTURE.md](ARCHITECTURE.md).

## Documents

[VISION](VISION.md) · [PRODUCT](PRODUCT.md) · [ARCHITECTURE](ARCHITECTURE.md) · [INFRASTRUCTURE](INFRASTRUCTURE.md) · [DECISIONS](DECISIONS.md) · [STATUS](STATUS.md) · [BACKLOG](BACKLOG.md) · [SECURITY](SECURITY.md) · [CONTRIBUTING](CONTRIBUTING.md) · [Third-party licenses](docs/third-party-licenses.md) · [Devlog](devlog/index.html) · [How we work: LOOP.md](LOOP.md)

## License

Original Pocket Brain code is released under the [MIT License](LICENSE). Pocket Brain does not include CrossPoint Reader code today. A future firmware binary that links GPL code (for example wolfSSL) would be distributed under the GPLv3 as a whole. See [docs/third-party-licenses.md](docs/third-party-licenses.md).

Pocket Brain is an independent project. It is not affiliated with Xteink, Espressif or the CrossPoint Reader project.
