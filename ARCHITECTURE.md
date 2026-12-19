# Architecture · Pocket Brain

> Last reviewed: 2026-12-17 (Loops 013, 015, 017 and 018) for the Desktop Hub: its component row and its section below. 2026-12-17 (Loop 011) for Pocket Habit on the device: its component rows and its section below. The rest was last reviewed on 2026-12-15 (Loop 004) and does not yet cover Loops 005 to 010; [STATUS.md](STATUS.md) is current. Built: `lib/pb_core` (Loop 001); `lib/pb_mcp`, `tools/pbsim`, the X4 Pro firmware skeleton (Loop 002); `lib/pb_memory` and the CrossPoint-based firmware build in `firmware/` (Loop 003); `lib/pb_tls`, pinned HTTPS, `pb-pair` and the device agent server (Loop 004). Everything marked *proposed* is a plan (see [DECISIONS.md](DECISIONS.md)).

## Vision in one paragraph

Pocket Brain turns the Xteink X4 Pro e-ink reader (ESP32-S3) into a pocket notebook that coding agents can reach. **V1** is an MCP server over Streamable HTTP on the home Wi-Fi, found with mDNS. Each agent gets its own revocable token with read or read+write permission, through a temporary QR-code pairing that the owner confirms on the device. A native OpenAI Secure MCP Tunnel client is studied next. **V2** (later) adds a compact semantic index on the microSD, with embeddings and PARA classification done by a remote API or the owner's Second Brain archivist. CrossPoint Reader is reused as the base firmware (D-008).

## System context

```mermaid
---
title: System context (scope: V1 target system, dashed = proposed, not built) · Last reviewed: 2026-12-15
---
flowchart LR
  owner([Owner])
  subgraph device[Trust boundary: Xteink X4 Pro]
    fw[CrossPoint with Pocket Brain screen]
    mcp[pb_mcp: tokens, pairing, MCP server]
    mem[pb_memory: BM25 index and note tools]
    sd[(microSD: PARA Markdown notes)]
  end
  subgraph lan[Trust boundary: home network]
    agent[Coding agent: Claude Code, Codex and others]
    tc[Official tunnel-client on a computer]
  end
  openai([ChatGPT or OpenAI API])

  owner -- buttons: pair, approve, revoke --> fw
  fw --> mcp
  mcp --> mem
  mem --- sd
  agent -- mDNS lookup _pocketbrain._tcp --> fw
  agent -- MCP over HTTPS, pinned certificate, bearer token --> mcp
  tc -. forwards to the LAN endpoint .-> mcp
  openai -. Secure MCP Tunnel, outbound only .-> tc
```

The diagram shows who can talk to the notebook. Agents on the home network reach the device directly, with a token that the owner granted on the device itself. Remote AI clients never reach the device directly: they go through a tunnel client that only makes outbound connections. It matters because the device has no flash encryption (D-007), so the network boundary and the per-agent tokens are the main protections. It leaves out the reader features of CrossPoint, the V2 index and USB access. Today the agent side runs in `pbsim` on the computer. The CrossPoint-based firmware builds with the memory engine, the HTTPS agent server and the pairing screen (D-018 to D-020). The firmware has never been uploaded or run.

## Components

| Component | Role | Status |
|---|---|---|
| `lib/pb_core` | PARA places, note path guard, front-matter parser. No Arduino dependency. | **Built (Loop 001)**, unchanged |
| `lib/pb_mcp` crypto | SHA-256, base64url, base32, constant-time compare; `RandomSource` and `Clock` interfaces | **Built (002)** |
| `lib/pb_mcp` tokens | Per-agent tokens, read/write scopes, hash-only storage, JSON persistence, at most 16 | **Built (002)** |
| `lib/pb_mcp` pairing | Temporary code (QR payload), approval on the device, one-time token delivery | **Built (002)** |
| `lib/pb_mcp` server | JSON-RPC: MCP 2026-07-28 and 2025-11-25; `tools/list` filtered by scope; `tools/call` | **Built (002)** |
| `lib/pb_mcp` http | Routes `/mcp`, `/pair`, `/pair/<id>`, `/.well-known/pocket-brain`; 401/403/405/413/415; mDNS description | **Built (002)** |
| `lib/pb_mcp` notebook tools | `pb_list_places` (read), `pb_capture_note` (write, through `NoteSink`) | **Built (002)** |
| `lib/pb_memory` index | Bounded BM25 over title, tags (weight 3) and body; 4 000 notes, 60 000 words, 32 KB per note | **Built (003)** |
| `lib/pb_memory` engine and tools | `NoteStore` interface; path guard on every path; `pb_memory_search`, `pb_read_note`, `pb_list_notes`; captures to `Inbox/<slug>-<hex>.md`, searchable at once | **Built (003)** |
| `lib/pb_mcp` tunnel | Secure MCP Tunnel message layer (poll decode, command dispatch, response build) | **Prototype (002)**, never connected |
| `tools/pbsim` | The device on the computer: HTTP/1.1 on 127.0.0.1, terminal as screen and buttons, notes in a folder | **Built (002)** |
| `src/main.cpp` | X4 Pro firmware skeleton: links pb_core + pb_mcp; with build-time Wi-Fi credentials it serves through Arduino `WebServer` and mDNS | **Builds; never uploaded** |
| `firmware/` | Pinned CrossPoint + 3 patches + overlay (`PocketBrainActivity`, `PocketBrainService`, `HalNoteStore` on the microSD) + the MIT libraries → x4pro image, size gate. Since Loop 022 the image holds the web portal and its page (RC6, 0.7.0): [docs/rc6-firmware.md](docs/rc6-firmware.md) | **Builds in CI (003); RC5 installed by the owner on 2026-12-17; RC6 built (022), never uploaded, never run on a reader** |
| `lib/pb_tls` | Device identity on mbedTLS 3.6.6: EC P-256 key, self-signed certificate, SPKI SHA-256 pin | **Built (004)** |
| `lib/pb_mcp` rate limit | Back-off per client address on bad tokens and pairing codes (429, Retry-After) | **Built (004)** |
| `lib/pb_portal` | The web portal's core (D-040 to D-045): sign-in code and one session, idle stop, request guard and security headers, note revision and check, routes `/portal` and `/portal/api/v1/…`; since Loop 016 the Pocket Habit history and correction, the trash and the kept versions. Owns no socket; linked into `pbsim` and, since Loop 022, into the firmware | **Built (014, 016), host-tested; in the RC6 image (022); never run on a reader** |
| `lib/pb_portal/web/portal.html` | The portal's page (D-046): one hand-written file, no build step, English and French. Notes and editor, Pocket Habit, import, export, kept versions. Served by `pbsim`; its logic is tested by Node from the same file, the page in headless Chromium. In the firmware as a committed gzip file with the two hashes of its policy (D-052, `tools/pbportal/embed_page.py`) | **Built (016), tested on a computer; in the RC6 image (022); never run on a reader** |
| `test/fixtures/portal-api` | The portal API as replayable exchanges, shared with the Desktop Hub | **Built (014, 016)**: 8 files |
| `tools/pbexchange`, `test/fixtures/exchange` | The exchange format `pocket-brain-export/1` (D-047): a reference tool in Python and 22 example files with the verdict each must get, shared with the Pocket Hub | **Built (016)**; the Hub's side is not built |
| `tools/pb-pair.sh` | One-command pairing from the QR text over pinned HTTPS; token saved 0600 | **Built (004)** |
| Device agent server (`firmware/overlay`) | `esp_https_server` on 8765, mDNS, pairing QR with pin, approve/deny, agent list, NVS persistence | **Compiled (004); never run** |
| `lib/pb_memory` habits | Check-in, log, journal and config notes under `Areas/Habits/`; the day note and its `NoteReplacer`; history over both; the `pb_habit_*` tools | **Built (008 to 011)**; day note not yet on the device |
| `lib/pb_ui` | The Pocket Habit screens as portable C++: `HabitApp` draws through a `Canvas` interface, takes taps as coordinates and the time as a value | **Built (011)**; in RC5, installed 2026-12-17; works well according to the owner, item-by-item checks not reported |
| Pocket Habit activity (`firmware/overlay`) | Thin host: maps `Canvas` to the reader's drawing calls, passes taps and the clock, holds the render lock around state changes | **Compiled (011); never run** |
| `tools/pbshots` | Draws every Pocket Habit screen to a PNG on a computer with the reader's font tables (GPLv3 label) | **Built (011)** |
| `tools/brand`, `tools/site`, `site/` | The project's public face: the mark and the composed images, and a static site whose landing page holds the live simulator. No part of the product depends on them ([docs/brand.md](docs/brand.md), [docs/site.md](docs/site.md)) | **Built (012)**; the site is not online |
| `hub/` Pocket Hub | The Desktop Hub on the owner's computer (Windows, Linux): local page on 127.0.0.1, simulated devices, plans with a typed phrase, hash-chained journal, dry-run executor only. Python standard library | **Built (013)**; firmware catalogue, read-only GitHub access and update assistant (018); no hardware path |
| V2 index | Compact embeddings index on microSD; PARA classification by remote API / archivist | Proposed (later) |

## Main flow: pairing, then an authenticated call

```mermaid
---
title: Pairing and first call (scope: built in pb_mcp and pb_tls, run by pbsim and the e2e test over pinned HTTPS) · Last reviewed: 2026-12-15
---
sequenceDiagram
  participant O as Owner at the device
  participant D as Device: HttpService
  participant A as Coding agent
  A->>D: POST /mcp without token
  D-->>A: 401 with WWW-Authenticate and how to pair
  O->>D: Pair agent, screen shows QR code with an 8-char code and the certificate pin
  A->>D: POST /pair with code, client name, scopes, over TLS pinned to the device key
  D-->>A: 202 with request id and poll path
  D->>O: Agent asks for read or write
  O->>D: Approve, may lower to read
  A->>D: GET /pair/request-id
  D-->>A: token, shown once
  A->>D: POST /mcp tools/list with Bearer token
  D-->>A: only the tools this token may call
```

The diagram shows the security promise of V1: no agent gets a token unless the owner, holding the device, approves it; the token is delivered once, and only over TLS checked against the pin the owner carried from the device screen. A wrong code five times or two minutes without an answer closes the pairing. It leaves out revocation (the owner removes a token on the device, the next call gets 401), the back-off after bad credentials (429) and the 2026-07-28 header checks. `tools/pb-pair.sh` plays the agent side of the pairing in one command.

## Pocket Habit on the device

```mermaid
---
title: Pocket Habit, who writes what (scope: built in Loop 011 for RC5, installed 2026-12-17) · Last reviewed: 2026-12-17
---
flowchart LR
  owner([Owner: taps on the reader])
  agent([Paired agent with the habits permission])
  subgraph fw[Firmware on the reader]
    host[Pocket Habit activity: thin host]
    ui[pb_ui: HabitApp, screens, tap zones]
    tools[pb_mcp server and pb_memory habit tools]
  end
  subgraph card[microSD, Areas/Habits]
    day[(Day note: one per day, rewritten)]
    chk[(Check-in notes: added, never changed)]
    log[(Log, journal and config notes: added)]
  end
  owner -- tap --> host
  host -- tap, time --> ui
  ui -- replace --> day
  ui -- add --> chk
  ui -- read --> log
  agent -- MCP over pinned HTTPS --> tools
  tools -- add only --> log
  tools -- read --> day
  tools -- read --> chk
```

*Two writers, two doors. The owner's taps go through the Pocket Habit screen, which is the only code that may rewrite a note, and only the day note. An agent goes through the MCP tools, which can add notes and never change one. Both read everything under `Areas/Habits/`, so the history adds the device's day notes and the agents' log notes.*

- **Why a rewritten note (D-032):** one tap per entry would mean dozens of files a day, and Undo would have to delete files. The day note makes Undo a rewrite.
- **Why a separate door:** the MCP engine is built without the `NoteReplacer`, so no tool call can reach it, whatever the request says.
- **Why a portable library:** the screens run unchanged on a computer. `test_ui` drives them by taps on a card held in memory, and `tools/pbshots` draws them with the reader's fonts. That checks the logic and the layout before any write to the device.
- **Two tasks on the reader:** drawing runs on a task with an 8 KB stack, input on another with 24 KB. Drawing never touches the card; every card read or write happens on the input task, under the render lock when it changes what the drawing reads.
- **Trade-off:** rewriting on FAT is "remove, then rename". A power cut between the two leaves a temporary file; the screen puts it back for today's note when it opens.
- **Not verified:** everything that needs the reader: the look of the greys, touch-target sizes, card and refresh times.

Details: [docs/pocket-habit.md](docs/pocket-habit.md).

## Desktop Hub (Pocket Hub)

Pocket Hub is the part of Pocket Brain that runs on the owner's computer, Windows or Linux, in the same repository (`hub/`, decision of 2026-12-17 recorded in D-035). It will back up the reader, restore it, install a firmware with a human confirmation, and later hold an assistant. **Loop 013 built only its base: the devices are simulated and the only executor is a dry run. Loop 015 rebuilt its page as a dashboard with six sections; it changed nothing in what the Hub can do. Loop 017 added a read-only list of the real serial ports on Windows, read from the registry, kept apart from the simulated bench (D-039). Loop 018 added the firmware catalogue (GitHub Releases, read-only), verified downloads, a release manifest and an update assistant feeding the dry run (D-060 to D-062); the real procedure is written for approval (D-063).**

```mermaid
---
title: Pocket Hub, parts and trust boundaries (scope - Loops 013 to 025 as built, dashed = later loops, not built) · Last reviewed 2026-12-18
---
flowchart LR
  owner([Owner])
  subgraph pc[Trust boundary: the owner's computer, 127.0.0.1 only]
    page[Page: six sections, no key, nothing stored in the browser]
    server[server.py: token per launch, Host and Origin checks, CSP]
    ops[operations.py: plan, phrase, expiry, journal]
    dry[DryRunExecutor: refuses every hardware action]
    sim[devices.py: simulated devices, 5 scenarios]
    real[esptool_exec.py: 5 esptool commands; the real runner built by cli.py only]
    mydev[mydevice.py: My device, the owner's port, real identify and backup on a phrase; install and restore behind a per-launch write lock]
    mcp[reader_mcp.py: MCP / My device, simulated by default, read tools only]
    link[mcp_link.py: pinned HTTPS, home network only, the only socket to the reader]
    secrets[(secret_store.py: reader token, DPAPI on Windows)]
    term[hardware command: one phase, a typed phrase]
    bflow[backup_flow.py: backup, install and rollback rehearsal jobs from the page, simulated reader and esptool]
    simstore[(simulated/backups: read-only files, never served)]
    usb[usb.py: read-only list of COM ports, on demand, Windows]
    registry[(Windows registry, read with KEY_READ)]
    releases[releases.py: catalogue, verified download or import, the only internet code]
    firmware[firmware.py and update.py: manifest, image header, 8 checks, prechecks]
    store[(Hub data folder: verified releases only)]
    assistant[Assistant and AI Builder: later, the key in secret_store, apart from the reader token]
  end
  github([GitHub Releases, public])
  reader[(X4 Pro reader)]
  openai([OpenAI API])

  owner -- opens the printed link --> page
  page -- same-origin JSON, session cookie --> server
  server --> ops
  ops --> dry
  server --> sim
  owner -- python -m pocket_hub hardware --> term
  term -- plan, phrase, journal --> ops
  ops -- from the terminal command --> real
  server -- choose, prepare, start, on the owner's click --> mydev
  mydev -- same plans, phrase, journal; writes only with the lock open and the same reader --> real
  mydev -- port chosen by the owner, read again before each job --> usb
  server -- prepare, start, follow, list --> bflow
  bflow -- same plan, phrase, journal; SimulatedEsptool --> real
  real -- simulated reads only, from the page --> simstore
  bflow -- an install names a verified image and a kept backup --> store
  real -. USB, each action on the owner's phrase; identify ran once from the terminal, never from the page .-> reader
  server -- GET /api/usb, on a click --> usb
  usb -- reads SERIALCOMM and Enum USB --> registry
  reader -- when plugged in, Windows records its COM port --> registry
  server -- releases, download, update check, on a click --> releases
  releases -- HTTPS GET, no token, GitHub hosts only --> github
  releases --> firmware
  releases -- kept only once verified --> store
  server -- a flash_app plan names only a verified image --> store
  server -- configure, pair, test, tools, read call, on a click --> mcp
  mcp -- token kept, never sent to the page --> secrets
  mcp -- real mode only --> link
  link -. Wi-Fi, port 8765, pin checked first; tested against a local server, never the reader .-> reader
  assistant -. later, through the same read-only link .-> mcp
  assistant -. HTTPS, key never in the page .-> openai
```

The diagram shows what exists and where the lines stop. Solid arrows are built and tested: the page talks only to its own server on 127.0.0.1; the server hands every operation to the operations layer, which hands it to the dry-run executor. Dashed parts are later loops or paths not yet used, each needing its own decision. Since Loop 019 (D-065) one path to the reader is built: the terminal command `hardware`, one phase per plan and typed phrase, through `esptool_exec.py`, the only module that may start a program. Its first phase, identify, ran once on the owner's reader (2026-12-17); backup and write have not. The page's plans keep the dry-run executor. Since Loop 020 (D-067) the page also takes backups through the same executor, but with `SimulatedEsptool`, which starts no program and opens no port; its files go to `simulated/backups`, read-only, apart from real ones, and the page receives records, never files or paths. Since Loop 021 (D-068) the same jobs include an install: it plans only with an image the Hub verified and a backup it kept in `simulated/backups`, and the simulated `write-flash` writes nothing. RC6 enters the catalogue only when its release folder is imported (Loop 023). A folder rebuilt under the same tag replaces the kept one, and the import names the replaced image's digest; a plan made for that image is refused when it starts (Loop 023a, `docs/rc6-readiness.md` §9). The only path to the internet is the read-only catalogue described below. It matters because a firmware write is the one action that can brick the reader, so the code that could do it is not written until the owner decides. The read-only list (Loop 017) is the one built part that sees the real world, and it sees it second-hand: it reads what Windows recorded about the ports it created, never the reader itself, and no port is opened. It feeds only the « Your reader » card; the operations layer never reads it, so a real port cannot become the target of a plan. The firmware catalogue (Loop 018, D-060 to D-062) is the one built part that reaches the internet: read-only, GitHub's public releases only, from one module. What it brings is kept only once `firmware.py` has recomputed and checked it, and a plan can name only such an image, still run dry. Since Loop 024 (D-070, proposed) the page has a second path to that executor, « My device » (`mydevice.py`): on the port the owner chose from the read-only list, read again before each job, it runs a real identify, and a real backup within 15 minutes of an identify, each after checks, a plan and a typed phrase. It gets the real runner from `cli.py` and builds none; in Loop 024 restore and install were refused `not_built`; it has run only against a simulated esptool ([docs/hub-hardware.md](docs/hub-hardware.md)). Since Loop 025 (D-072, D-073, proposed) « My device » also builds install (0x10000) and restore (0x0), each behind a write lock the owner opens in the page for this launch, and restore only for a backup whose keyed reader reference matches the identified reader; tested only against the simulated esptool. Loop 025 also adds the reader's MCP link (D-074, D-075, proposed): `reader_mcp.py` is simulated by default; in real mode, `mcp_link.py` is the one module that opens a socket to the reader, on a private address, after checking the pinned key; the token, approved on the reader for the `read` scope, stays in `secret_store.py` (DPAPI) and never reaches the page ([docs/hub-mcp.md](docs/hub-mcp.md)). It has never reached the reader. It leaves out the RC6 web portal on the reader, which is a separate component, and the inside of the page, which is the next diagram.

### The page (Loop 015)

The page is plain HTML, CSS and JavaScript modules served by the Hub: no build step, no dependency, no file from another host, its typeface included (D-037). It has six sections, each with an address after the `#` sign: Home, Device, Firmware, Backups, Assistant, Settings.

```mermaid
---
title: The page's parts and who may talk to the Hub (scope - Loop 015 as built) · Last reviewed 2026-12-17
---
flowchart TB
  subgraph tab[Browser tab: one page, no browser storage]
    html[index.html: six sections, drawings, English text]
    css[style.css: ink on paper, checkerboard for simulated, dashed for later]
    app[app.js: asks the Hub, draws, moves focus]
    core[core.mjs: reasoning only - route, mode, cards, steps, plan request]
    strings[strings.mjs: French and the sentences built at run time]
    addr[(Address after the hash sign: section, language, theme)]
  end
  server[Hub server on 127.0.0.1]
  node([Node test runner])
  chromium([Chromium, optional])

  html --> app
  css --> html
  app --> core
  app --> strings
  addr --> app
  app -- same-origin JSON, through one function --> server
  node -- imports them, no browser --> core
  node --> strings
  chromium -- drives the real page against a real Hub --> html
```

The diagram shows why the page can be tested without a browser and why only one file can reach the Hub. `core.mjs` decides everything that matters (which section an address means, whether the Hub's state is a simulation, what each card says, which first steps are done, what a plan request contains) and touches neither the page nor the network, so Node runs it as it is. `app.js` is the only file that calls the Hub, through a single function, and it draws what `core.mjs` decided. The choices of language and appearance live in the address, so nothing is written to the browser. It matters because the page's main promise is a negative one, never to show a simulation as a real reader, and a promise like that is kept in one small function with its own tests rather than spread over the drawing code. It leaves out the styles' detail and the planner's inner states.

```mermaid
---
title: What the page says about the Hub's state (scope - Loop 015 as built) · Last reviewed 2026-12-17
---
stateDiagram-v2
  [*] --> Loading
  Loading --> Simulation: status says simulated and hardware disabled
  Loading --> UnknownState: status says anything else
  Loading --> NotAnswering: no answer
  Simulation --> NotAnswering: a request gets no answer
  Simulation --> KeyNoLongerValid: answer 401
  Simulation --> AnsweredWithError: answer 500 or more
  UnknownState --> NotAnswering: a request gets no answer
  NotAnswering --> Simulation: Try again and the Hub answers
  NotAnswering --> KeyNoLongerValid: the Hub was started again
  AnsweredWithError --> Simulation: Try again and the Hub answers
  KeyNoLongerValid --> [*]: open the new address from the terminal
```

The states are the words the page shows. There is no state called « real »: the page says « Simulation » only when the Hub reports both a simulated device source and disabled hardware actions, and « Unknown state » for anything else, with every device tagged « Unverified » and the rehearsals switched off. When the Hub stops answering, the page keeps what it last received and says so in a bar that stays in view; when the Hub was started again, its key is new and the page cannot be reused. It matters because the owner must never read a made-up reader as his own, and must never act on a page that has lost its Hub without being told. It leaves out the moment between two refreshes: the page does not watch the Hub, it asks again on an action, on coming back to the tab, or on Refresh.

### One operation

```mermaid
---
title: One operation, from plan to dry run (scope - Loop 013 as built) · Last reviewed 2026-12-17
---
sequenceDiagram
  actor O as Owner
  participant P as Page
  participant S as Hub server
  participant Ops as Operations
  participant X as DryRunExecutor
  O->>P: choose flash_app, device, image and backup digests
  P->>S: POST /api/plans
  S->>Ops: build plan from request and device
  Ops-->>P: plan id, steps, phrase "flash sim-x4pro-2 f762"
  O->>P: types the phrase
  P->>S: POST /api/plans/id/confirm
  Ops-->>P: confirmed, or refused and journaled
  O->>P: Run
  P->>S: POST /api/plans/id/execute
  Ops->>Ops: check expiry, device and backup age again
  Ops->>X: run plan
  X-->>P: refused, hardware disabled, steps that would run
```

The sequence shows the three human moments: choosing, typing the phrase, pressing Run. The plan's id is the SHA-256 of its canonical JSON, so the same request gives the same plan and phrase, and the phrase ends with the first four hex digits of that id: a phrase typed for one plan cannot confirm another. A plan lives five minutes and runs once. A write needs the digest of a backup of that same device taken less than 24 hours earlier, checked again at the last moment. Erase and eFuse operations cannot be expressed. Every step, accepted or refused, is a journal entry whose hash covers the previous one. It leaves out what a real executor will add: the backup itself, digests read back from the device, and the log on disk.

### The rules it keeps

| Rule | Why |
|---|---|
| Binds 127.0.0.1 only; no option to change it; SO_EXCLUSIVEADDRUSE on Windows | No other computer, and no other program on the same port, can reach it |
| A random key per launch, in an HttpOnly SameSite=Strict cookie | A web page open in the same browser cannot call the Hub |
| `Host` must be the Hub's own (421) and a POST needs its `Origin` (403) and JSON (415) | Against DNS rebinding and cross-site forms |
| No import that can run a program, open a port or load native code (`test_safety.py`) | The dry run cannot be bypassed by accident; adding a real executor is a visible change |
| No key in the page | The OpenAI key of the later assistant stays in the operating system's keyring, on the server side |
| The page's files are an exact list (`server.STATIC`); the policy allows scripts, styles and fonts from the Hub only | No request leaves the computer, and a file dropped in `web/` is not served by accident |
| The page stores nothing in the browser; language and appearance are in its address | Nothing to clear, nothing left behind, nothing another page could read |
| The limits the page shows come from `GET /api/rules`, which returns the constants the checks use | The page cannot drift from the Hub, and it validates nothing itself |
| The page knows « simulation », « unknown » and « loading », and has no word for « real » | A later real device source must change the page on purpose, with its own decision |

## MCP protocol handling

| Request | 2026-07-28 (has `_meta` protocolVersion) | 2025-11-25 and 2025-06-18 |
|---|---|---|
| Headers | `MCP-Protocol-Version` must equal `_meta`; `Mcp-Method` must equal the method; `Mcp-Name` on `tools/call`; mismatch → 400, `-32020` | Unknown `MCP-Protocol-Version` → 400 |
| Discovery | `server/discover` (supportedVersions, capabilities, serverInfo in `_meta`, `ttlMs`, `cacheScope: private`) | `initialize` (echoes a supported version, else 2025-11-25) |
| `ping` | Not part of the revision → 404, `-32601` | Returns `{}` |
| `tools/list` | Adds `resultType`, `ttlMs`, `cacheScope` | Plain list |
| Notifications | 202, empty body | 202, empty body |
| Unsupported version | 400, `-32022` with `supported` and `requested` | — |

Sources: [MCP specification](https://modelcontextprotocol.io/specification) (revisions 2026-07-28 and 2025-11-25, read 2026-12-15).

## Web portal on the reader (host-tested in Loops 014 and 016, in the firmware since Loop 022, never run on a reader)

The portal is the owner's own way in, from a browser on the same Wi-Fi: a third door next to the reader's screens and the agents' MCP. It is specified in five documents ([overview and constraints](docs/web-portal.md), [API](docs/web-portal-api.md), [security](docs/web-portal-security.md), [data](docs/web-portal-data.md), [exchange format](docs/exchange-format.md)); its core is built as a library and its page as one file. **No firmware file uses them yet.**

```mermaid
---
title: The portal's layers and who hosts them (scope: lib/pb_portal and its page, tested on a computer, and the firmware host built in Loop 022 and never run) · Last reviewed: 2026-12-18
---
flowchart TD
  page["The page, portal.html, in a browser: built"]
  hubc["Pocket Hub as a program: its side is not built"]
  subgraph hosts["Who feeds it a parsed request"]
    sim["tools/pbsim over HTTPS: built"]
    tests["test_portal and the fixtures: built"]
    fw["PocketBrainService on the reader: built, never run"]
  end
  subgraph lib["lib/pb_portal"]
    guard["Request guard: Host, Origin, Sec-Fetch-Site"]
    auth["PortalAuth: code, one session, CSRF, expiry"]
    routes["Routes: session, notes, import check, Pocket Habit, trash and kept versions"]
    check["check_note and the revision"]
    guard --> auth --> routes --> check
  end
  page --> sim
  hubc -.-> sim
  sim --> guard
  tests --> guard
  fw -.-> guard
  routes --> store["NoteStore: list, read, create"]
  routes --> habit["pb_memory: Pocket Habit's own history and day-note writer"]
  check --> replacer["NoteReplacer: replace, after a copy to .pocketbrain/history"]
  routes --> remover["NoteRemover: remove, after a copy to .pocketbrain/trash"]
  routes --> idle["IdleStop: stops the server after the quiet time the owner set on the reader, 15 minutes by default"]
```

Read it from the top: the page, or a program, talks to a host; the host hands the library a request it has already parsed; the request passes the guard, then the session, then a route; a write is checked before it reaches the card. Solid arrows are built and tested on a computer. The dotted arrow from the firmware is built since Loop 022 and compiled into the RC6 image, but it never ran on a reader; the other dotted arrow is the Pocket Hub's own client, which is that stream's work.

| Rule | Where it is enforced |
|---|---|
| The portal and MCP share the server and nothing else: neither door's token opens the other | `PortalService` never sees the token store; `test_isolation` |
| A note is replaced only for the revision that was read (SHA-256 of its bytes), and the replaced version is kept first | `PortalService::write_note` (D-043) |
| Nothing is written that Pocket Habit or the search could not read back | `check_note` uses the parsers of `lib/pb_core` and `lib/pb_memory` |
| The reader stays thin: one page in one file, one request at a time, exports built by the client | D-044; [docs/web-portal.md](docs/web-portal.md) §4 |
| The portal never erases: a removed note goes to a trash, a replaced one to the history, and both can be brought back | `PortalService::delete_note`, `history/list`, `history/read` (D-049) |
| A Pocket Habit day is written by Pocket Habit's own writer, also when the correction comes from the page | `habits/day/render` calls `day_note_markdown` (D-050) |
| An archive is the same file for the page and for the Pocket Hub, and each side can check the other's | [docs/exchange-format.md](docs/exchange-format.md), `tools/pbexchange`, `test/fixtures/exchange` (D-047) |
| Text from a note never becomes markup in the page | the page builds its elements and uses text nodes only; `test/web/portal_logic.test.js` reads the page for it |

## Constraints

- **Memory:** measured on the X4 Pro build: 29.8 KB static RAM and 423 KB flash without network; 49.1 KB and 1.0 MB with Wi-Fi, WebServer and mDNS. 8 MB PSRAM for buffers. Details in [docs/esp32s3-resources.md](docs/esp32s3-resources.md).
- **Bounds:** MCP body 64 KB, capture 8 KB, client name 48 bytes, 16 tokens, 4 KB front matter.
- **Security:** no flash encryption (D-007); tokens stored as hashes; plain HTTP on the LAN in V1 (D-013). See [docs/security-tls-secrets.md](docs/security-tls-secrets.md).
- **Licensing:** Pocket Brain sources MIT; a CrossPoint-based binary is GPLv3 (D-009, [docs/crosspoint-integration.md](docs/crosspoint-integration.md)).
- **Device safety:** nothing is uploaded without the owner's explicit authorisation and a tested restore ([docs/backup-and-recovery.md](docs/backup-and-recovery.md)).
