<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/brand/mark-dark.svg">
    <img src="docs/brand/mark-light.svg" width="92" alt="The Pocket Brain mark: a round smiling face with a two-leaf sprout">
  </picture>
</p>

<h1 align="center">Pocket Brain</h1>

<p align="center"><b>Your life dashboard, in your pocket. No cloud, no pings.</b></p>

<p align="center">
  Pocket Brain turns a small e-ink reader into a daily check-in, a habit log and a notebook your AI agents can read.
  Everything is plain Markdown on a memory card. No account to create.
</p>

<p align="center">
  <a href="https://sonixz.github.io/pocket-brain/"><b>Try it in a browser</b></a> ·
  <a href="#where-it-stands">Where it stands</a> ·
  <a href="#put-it-on-a-reader">Put it on a reader</a>
</p>

<p align="center">
  <img src="docs/brand/hero.png" width="830" alt="Three Pocket Habit screens on a drawn reader: a morning question about energy, the Today page with a readiness score and habit tiles, and thirty days of trends">
</p>

<p align="center"><sub>Screens drawn by the firmware's own code on a computer, with made-up data. They are not photos of a device.</sub></p>

## Three things, one small device

| Your day | Your notes | Your AI |
|---|---|---|
| Check in each morning, log a habit in one tap, start a focus session, look back over 30 days. One tap to log, one tap to take it back. This part is called **Pocket Habit**. | Everything is a Markdown file in folders on the memory card. Pull the card out and read it anywhere. | Your coding agents can search and file notes over your own Wi-Fi, through MCP. You approve each agent on the device, and you can take its key back there. |

The reader works on its own. Wi-Fi and agents are extras you switch on when you want them. No AI model runs on the device and no port is opened to the internet.

## A minute in the morning, a tap during the day

<p align="center">
  <img src="docs/brand/screens/question.png" width="196" alt="A morning question: How is your energy this morning? with buttons from 1 to 10">
  <img src="docs/brand/screens/timer.png" width="196" alt="A running deep work session: 47 minutes, a row of squares filling up, and the words One thing at a time">
  <img src="docs/brand/screens/summary.png" width="196" alt="The summary of the morning routine: sleep, energy, mood, body, pain, calm, motivation and the priority of the day">
  <img src="docs/brand/screens/trends-30.png" width="196" alt="Thirty days of small bar charts for readiness, the six gauges, the good habits and the habits to watch">
</p>

- **One question per screen.** Ten in the morning, seven in the evening. Each one can be skipped.
- **One thing at a time.** A session shows the elapsed time and nothing else.
- **Thirty days at a glance.** Also 7 and 90.

More screens and the note formats: [docs/pocket-habit.md](docs/pocket-habit.md).

## Try it in a browser

You do not need a reader. **[Open the site](https://sonixz.github.io/pocket-brain/)** and click the screen as you would touch the reader. Everything it shows is example data.

The simulator is one HTML file with no build step, so it also runs from a copy of the repository:

```sh
git clone https://github.com/sonixz/pocket-brain.git
# then open pocket-brain/tools/pbmock/index.html in a browser
```

The simulator is the design prototype. It is one step ahead of the firmware: its journal, its guide and its dot charts are not built yet ([docs/pocket-habit-ui.md](docs/pocket-habit-ui.md)).

`make site` assembles the project site (a landing page, this simulator and the devlog) into `build/site`. See [docs/site.md](docs/site.md).

## Where it stands

As of 17 December 2026. The project is pre-alpha and has one user.

| State | What |
|---|---|
| **On a device** | Release candidate 5 is installed on one reader, the Xteink X4 Pro. With release candidate 4 on that reader, agents searched, read and captured notes over MCP on the local Wi-Fi, and pairing and revoking happened on the touch screen. |
| **Installed, works well** | The screens above: release candidate 5, installed on 17 December 2026. Its user says it works well; the detailed checks on the panel are not written up yet, and a few small defects are listed in [BACKLOG.md](BACKLOG.md). |
| **Started** | Pocket Hub, a page on your computer to back up and update the reader. It is a dashboard with six sections that shows simulated readers only and says so everywhere; it cannot touch a reader yet. |
| **Designed** | The journal, the guide and the dot charts of the simulator. |
| **Later** | Remote access through an outbound-only tunnel, and search by meaning. See [ROADMAP.md](ROADMAP.md) and [BACKLOG.md](BACKLOG.md). |

The full state, with the evidence for each line, is in [STATUS.md](STATUS.md). The story of each loop is in the [devlog](devlog/index.html).

## Put it on a reader

> [!WARNING]
> Writing firmware can leave a reader unusable. Make a full backup first and test that you can restore it. Nothing in this repository writes to a device by itself: every step is a command you choose to run.

Pocket Brain supports one device today: the Xteink X4 Pro (ESP32-S3, 16 MB flash). It is built on [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader), and every CrossPoint feature is kept.

1. Read [docs/backup-and-recovery.md](docs/backup-and-recovery.md) and make a full backup.
2. Go through the checklist in [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md).
3. Build the firmware and follow [docs/flash-procedure.md](docs/flash-procedure.md). It writes the application partition only and ends with the way back.

## How it fits together

```mermaid
---
title: Pocket Brain in one picture (scope - the reader, its card and an agent) · Last reviewed 2026-12-17
---
flowchart LR
  You([You]) -->|taps| Screens[Pocket Habit screens]
  Screens --> Card[(Memory card<br/>Markdown notes)]
  Agent([Your AI agent]) -->|MCP over your Wi-Fi| Server[MCP server on the reader]
  You -->|approves or revokes<br/>on the device| Server
  Server --> Card
```

The diagram shows the two ways into the notes. Your taps go straight to the card, with no network. An agent goes through the MCP server on the reader, and only after you approved it on the device. It matters because the card is the single place where everything lives, as plain files. It leaves out the search index, HTTPS and the permission levels: see [ARCHITECTURE.md](ARCHITECTURE.md).

## For developers

```sh
make test     # host build with sanitizers, and every unit test
make e2e      # starts the device simulator and drives it over pinned HTTPS like an agent
make shots    # draws every Pocket Habit screen to an image with the reader's fonts
make site     # assembles the project site into build/site
make hub      # Pocket Hub, the Desktop Hub: a page on 127.0.0.1 (simulated devices, dry run only)
```

The portable C++17 libraries are in `lib/` and are tested on a computer. The reader's firmware is in `firmware/`, as a pinned CrossPoint commit plus three small patches and an overlay. The Desktop Hub for Windows and Linux is in `hub/`; this version is a dashboard over simulated readers and cannot touch a real one ([hub/README.md](hub/README.md)). [docs/development.md](docs/development.md) has the prerequisites, every command, the repository map, the MCP simulator and the firmware build.

## Documents

[VISION](VISION.md) · [PRODUCT](PRODUCT.md) · [ARCHITECTURE](ARCHITECTURE.md) · [INFRASTRUCTURE](INFRASTRUCTURE.md) · [DECISIONS](DECISIONS.md) · [STATUS](STATUS.md) · [BACKLOG](BACKLOG.md) · [ROADMAP](ROADMAP.md) · [SECURITY](SECURITY.md) · [CONTRIBUTING](CONTRIBUTING.md) · [Brand](docs/brand.md) · [Third-party licenses](docs/third-party-licenses.md) · [Devlog](devlog/index.html) · [How we work: LOOP.md](LOOP.md)

## License

Original Pocket Brain code is released under the [MIT License](LICENSE). It vendors ArduinoJson (MIT) for host builds. The `firmware/` folder holds three small patches to CrossPoint Reader and new firmware files: these are GPL-3.0-or-later ([firmware/LICENSE](firmware/LICENSE)). CrossPoint itself is fetched at build time and is not stored here. The firmware binary links wolfSSL and is therefore distributed under the GPLv3 as a whole. The simulator ships the Ubuntu typeface, unmodified, under the Ubuntu Font Licence 1.0. See [docs/crosspoint-integration.md](docs/crosspoint-integration.md) and [docs/third-party-licenses.md](docs/third-party-licenses.md).

Pocket Brain is an independent project. It is not affiliated with Xteink, Espressif, the CrossPoint Reader project or Canonical.
