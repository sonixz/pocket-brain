# Development · Pocket Brain

Everything a developer needs to build, test and explore the project on a computer. No reader is needed for any command on this page, and none of them writes to a device.

For what the product is, see the [README](../README.md). For how the parts fit, see [ARCHITECTURE.md](../ARCHITECTURE.md).

## Prerequisites

- Linux, macOS or WSL 2 with `g++` (C++17) and `make`.
- Optional: `clang-format` 19 for formatting, `clang-tidy` 19 for static analysis, and [PlatformIO Core](https://docs.platformio.org/) to build the firmware.
- Optional: a Chromium-based browser that supports `--headless`, to redraw the simulator screenshots and the brand images.
- Optional: Node.js 20 or later, for the tests of the web portal page's logic (`bash test/web/run.sh`; seen passing with Node 20, 22 and 24). Nothing is installed from npm. Without Node, `make test` says it skipped them; in CI their absence is a failure.
- Optional: a Python that has the Playwright module and its Chromium, for `make portal-page`.
- For the Desktop Hub (`hub/`): Python 3.10 or newer, on Linux, WSL or Windows; `ruff` 0.8.6 and `mypy` 1.14.1 for its lint; Node.js 20 or newer for the tests of its page's logic (skipped without it, except in CI); optionally Playwright and a Chromium for the tests of the page in a browser ([hub/README.md](../hub/README.md#test-it)).

## Commands

```sh
make test          # builds with sanitizers, runs the core, MCP, memory, TLS, screen and portal unit tests, the firmware's note store against a stand-in card, and pbcard checks
make e2e           # starts pbsim and drives it over pinned HTTPS like a coding agent, then like the web portal's page, then replays the reader's MCP contract
make portal-page   # the web portal's page in headless Chromium against pbsim (PYTHON=<a Python with Playwright>)
make portal-page-firmware  # the same test against the page as the firmware carries it: gzip bytes and policy hashes from the build
make portal-gzip   # after changing lib/pb_portal/web/portal.html: writes portal.html.gz again (commit both; the builds and tests refuse a stale file)
make shots         # draws every Pocket Habit screen to an image, with the reader's fonts (needs the reader's source tree)
make brand         # redraws the brand images in docs/brand/ (needs make shots' tool and a headless browser)
make site          # assembles the project site into build/site
make tidy          # static analysis (clang-tidy 19)
make bench         # index time and heap for 1 000 synthetic notes
make lint          # strict compile, all warnings are errors
make format-check  # clang-format check (make format to fix)
make scan          # public-safety scan: secrets and hardware identifiers
make hub           # Pocket Hub, the Desktop Hub: prints one 127.0.0.1 link (simulated devices, dry run only)
make hub-test      # its unit, HTTP, safety and page tests (also: hub-lint, hub-format-check)
python3 -I tools/flashimg/flashimg.py check-app <backup.bin> <firmware.bin>   # offline, read-only
```

On a slow disk (a Windows folder seen from WSL, for example), put the build output on a Linux folder: `make BUILD=/some/linux/folder test`.

## Repository map

| Path | What it is |
|---|---|
| `lib/pb_core` | A portable C++17 core: the PARA place model, a path guard that rejects path traversal and names that would break on FAT cards, and a bounded front-matter parser. |
| `lib/pb_mcp` | The MCP service: per-agent tokens (stored as hashes), device-confirmed pairing, MCP 2026-07-28 and 2025-11-25, HTTP routing, and two tools (`pb_list_places`, `pb_capture_note`). |
| `lib/pb_tls` | The device identity for HTTPS: its own key, a self-signed certificate and the pin agents check. |
| `lib/pb_memory` | The notebook memory: a bounded BM25 search over the notes, the tools `pb_memory_search`, `pb_read_note` and `pb_list_notes`, and the habit notes and tools ([pocket-habit.md](pocket-habit.md)). |
| `lib/pb_portal` | The web portal for the owner's browser: sign-in by a code, one session, the routes under `/portal`, and the page itself in `web/portal.html` ([web-portal.md](web-portal.md)). Runs in the simulator; not in the firmware. |
| `lib/pb_ui` | The Pocket Habit screens for the reader, as plain C++ that also runs on a computer: the Today page, one-tap logging with Undo, routines, timed sessions and trends. |
| `lib/pb_profile` | A prototype (Loop 026): the judge of a Pocket Habit profile, the engine that computes a day from it, and the choice of the profile in use on a card ([pocket-habit-engine.md](pocket-habit-engine.md)). Host only: the firmware build does not copy it. |
| `firmware/` | The X4 Pro firmware: a pinned CrossPoint commit, three small patches and an overlay with the Pocket Brain and Pocket Habit screens ([firmware/README.md](../firmware/README.md)). |
| `tools/pbcard` | A read-only command-line tool that checks a card folder before it goes into the device. |
| `tools/pbprofile` | A read-only command-line tool that judges a profile, runs a contract folder, and computes a day for a card folder. |
| `tools/pbsim` | The device on your computer. It indexes a card folder and serves MCP over pinned HTTPS on 127.0.0.1; your terminal plays the device's screen and buttons. |
| `tools/pb-pair.sh` | Pairs an agent in one command. |
| `tools/pbshots` | Draws every Pocket Habit screen to an image, with the reader's fonts and made-up data ([tools/pbshots/README.md](../tools/pbshots/README.md)). |
| `tools/pbmock` | The Pocket Habit design prototype as a clickable page with example data ([pocket-habit-ui.md](pocket-habit-ui.md)). |
| `tools/brand`, `tools/site` | The brand images and the project site ([brand.md](brand.md), [site.md](site.md)). |
| `tools/flashimg` | Offline, read-only checks of a flash backup and a firmware image. |
| `tools/pbexchange` | Checks, lists, packs and unpacks an export of the notebook: the reference for the archive the portal and the Pocket Hub exchange ([exchange-format.md](exchange-format.md)). |
| `hub/` | Pocket Hub, the Desktop Hub for Windows and Linux: a page on 127.0.0.1 to see the reader and plan operations on it. Today: a dashboard with six sections over simulated devices, dry run only ([hub/README.md](../hub/README.md)). |
| `test/` | Host unit tests and the end-to-end script. |
| `loops/`, `devlog/` | The mission and report of each loop, and its story for humans ([LOOP.md](../LOOP.md)). |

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

Type `approve` in pbsim. `pb-pair` then saves the token in `~/.config/pocket-brain/localhost.token` (mode 600) and the certificate next to it. It prints the command that adds Pocket Brain to Claude Code. Add `--write` to ask for write permission. `tokens` in pbsim lists paired agents and `revoke <id>` removes one. `idle` shows the automatic stop and `idle 30` changes it, as the Ready menu of the reader does (15, 30, 60, 120, or 0 for none; anything else gives 15); an agent then reads the new rule in the `instructions` of `initialize`. By default the simulator never stops on its own; `--idle-stop-minutes 15` starts it as a reader with nothing chosen.

pbsim reads the notes in `build/pbsim/card` (put a few `.md` files in `Projects/` or `Areas/` before `make sim`). Ask what you know about something:

```sh
curl -s -k --pinnedpubkey 'sha256//<PIN printed by pbsim>' \
  -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
  -H "Authorization: Bearer $(cat ~/.config/pocket-brain/localhost.token)" \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"pb_memory_search","arguments":{"query":"e-ink reader"}}}' \
  https://localhost:8765/mcp
```

`-k` only skips the certificate-authority check. `--pinnedpubkey` still refuses any certificate that is not the device's. The answer lists the best notes first, with their path and a short excerpt. `pb_read_note` returns one note and `pb_list_notes` lists them. See [test/e2e/pbsim_e2e.sh](../test/e2e/pbsim_e2e.sh) for every request.

pbsim serves the nine tools the firmware registers, the Pocket Habit ones included (pair with `tools/pb-pair.sh … --habits` to be offered them). `make sim SIM_ARGS="--clock 2026-12-17T09:05"` fixes the reader's date and time, so that answers with dates are the same on any day.

## The reader's MCP contract

What a program such as Pocket Hub can rely on is written down in [contracts/reader-mcp/1/](../contracts/reader-mcp/1/README.md) and explained in [reader-mcp.md](reader-mcp.md). `make e2e` replays its six exchanges against pbsim:

```sh
python3 -I test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim                         # as a read-only client
python3 -I test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim --with-refused-writes   # and the writes the reader refuses
python3 -I test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim --only 02 --record /tmp/answers   # what the server really answered
```

The probe pins the server's key before it sends a byte and talks to this computer only. When the reader's code changes an answer on purpose, record the new answers with `--record`, read them, and update the fixture and `contract.json` in the same commit; fixture 05 fails when a tool's description or input schema changes.

## A Pocket Habit profile

A profile (`pocket-habit-profile/1`) is a design of Loop 026 that no firmware reads; its contract is [contracts/pocket-habit-profile/1/](../contracts/pocket-habit-profile/1/README.md) and its architecture [pocket-habit-engine.md](pocket-habit-engine.md). `make test` builds the judge and the engine (`lib/pb_profile`, a host library the firmware build does not copy) and runs them on the contract:

```sh
build/host/pbprofile check my-profile.json          # valid, or each problem: a code, a field, a sentence
build/host/pbprofile contract contracts/pocket-habit-profile/1    # the 85 examples and the 10 scenarios
build/host/pbprofile today <card folder> 2027-06-17               # the profile in use in that folder, and that day
python3 -I tools/pbprofile/check_schema.py contracts/pocket-habit-profile/1   # the examples against the schema alone
```

Adding an example or a scenario: write the verdict or the expected numbers by hand first (`expected.json`, the scenario's `expected`), then run the judge. `make test` fails on an example with no verdict. Loop 028's presets are run too when `contracts/pocket-habit-presets/1` is in the tree; when it is not, `make test` says they were not run.

## Try the Pocket Habit screens

- **The design prototype:** open `tools/pbmock/index.html` in a browser ([tools/pbmock/README.md](../tools/pbmock/README.md)).
- **The firmware's own screens, as images:** `make shots` after `firmware/build.sh` has fetched the reader's source tree. The images land in `build/pbshots`.

## Build the firmware (no upload)

```sh
firmware/build.sh        # CrossPoint + Pocket Brain for the X4 Pro (about 7 minutes the first time)
firmware/release.sh      # the same, plus ELF, build info, GPLv3 source bundle and SHA256SUMS in build/release/
pio run -e x4pro         # the small standalone skeleton
```

The build is reproducible: the same sources give the same `firmware.bin` bytes on any machine. Neither script touches a device.

Release candidates 1 to 4 have run on one X4 Pro. That does not make an install safe on yours. Do **not** run `pio run -t upload`, `esptool` or a serial monitor against your reader before you have a full backup and a restore path you tested. See [pre-flash-readiness.md](pre-flash-readiness.md), [flash-procedure.md](flash-procedure.md) and [backup-and-recovery.md](backup-and-recovery.md).

## Remote access

Pocket Brain never opens a public inbound port. Remote access, when you want it, goes through an outbound-only tunnel client (OpenAI Secure MCP Tunnel). Each user configures their own keys and permissions, and none of that lives in this repository. It is a study and a prototype today, never connected: [secure-mcp-tunnel-study.md](secure-mcp-tunnel-study.md).
