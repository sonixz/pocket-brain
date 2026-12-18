# Architecture · Pocket Brain

> Last reviewed: 2026-12-17 (Loop 011) for Pocket Habit on the device: its component rows and its section below. The rest was last reviewed on 2026-12-15 (Loop 004) and does not yet cover Loops 005 to 010; [STATUS.md](STATUS.md) is current. Built: `lib/pb_core` (Loop 001); `lib/pb_mcp`, `tools/pbsim`, the X4 Pro firmware skeleton (Loop 002); `lib/pb_memory` and the CrossPoint-based firmware build in `firmware/` (Loop 003); `lib/pb_tls`, pinned HTTPS, `pb-pair` and the device agent server (Loop 004). Everything marked *proposed* is a plan (see [DECISIONS.md](DECISIONS.md)).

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
| `firmware/` | Pinned CrossPoint + 3 patches + overlay (`PocketBrainActivity`, `HalNoteStore` on the microSD) + the MIT libraries → x4pro image, size gate | **Builds in CI (003); never uploaded** |
| `lib/pb_tls` | Device identity on mbedTLS 3.6.6: EC P-256 key, self-signed certificate, SPKI SHA-256 pin | **Built (004)** |
| `lib/pb_mcp` rate limit | Back-off per client address on bad tokens and pairing codes (429, Retry-After) | **Built (004)** |
| `lib/pb_portal` | The web portal's core (D-040 to D-045): sign-in code and one session, idle stop, request guard and security headers, note revision and check, routes `/portal` and `/portal/api/v1/…`; since Loop 016 the Pocket Habit history and correction, the trash and the kept versions. Owns no socket; linked into `pbsim`, **not into the firmware** | **Built (014, 016), host-tested; not on the reader** |
| `lib/pb_portal/web/portal.html` | The portal's page (D-046): one hand-written file, no build step, English and French. Notes and editor, Pocket Habit, import, export, kept versions. Served by `pbsim`; its logic is tested by Node from the same file, the page in headless Chromium | **Built (016), tested on a computer; not on the reader** |
| `test/fixtures/portal-api` | The portal API as replayable exchanges, shared with the Desktop Hub | **Built (014, 016)**: 8 files |
| `tools/pbexchange`, `test/fixtures/exchange` | The exchange format `pocket-brain-export/1` (D-047): a reference tool in Python and 22 example files with the verdict each must get, shared with the Pocket Hub | **Built (016)**; the Hub's side is not built |
| `tools/pb-pair.sh` | One-command pairing from the QR text over pinned HTTPS; token saved 0600 | **Built (004)** |
| Device agent server (`firmware/overlay`) | `esp_https_server` on 8765, mDNS, pairing QR with pin, approve/deny, agent list, NVS persistence | **Compiled (004); never run** |
| `lib/pb_memory` habits | Check-in, log, journal and config notes under `Areas/Habits/`; the day note and its `NoteReplacer`; history over both; the `pb_habit_*` tools | **Built (008 to 011)**; day note not yet on the device |
| `lib/pb_ui` | The Pocket Habit screens as portable C++: `HabitApp` draws through a `Canvas` interface, takes taps as coordinates and the time as a value | **Built (011)**; in RC5, installed 2026-12-17, not yet checked on the reader |
| Pocket Habit activity (`firmware/overlay`) | Thin host: maps `Canvas` to the reader's drawing calls, passes taps and the clock, holds the render lock around state changes | **Compiled (011); never run** |
| `tools/pbshots` | Draws every Pocket Habit screen to a PNG on a computer with the reader's font tables (GPLv3 label) | **Built (011)** |
| `tools/brand`, `tools/site`, `site/` | The project's public face: the mark and the composed images, and a static site whose landing page holds the live simulator. No part of the product depends on them ([docs/brand.md](docs/brand.md), [docs/site.md](docs/site.md)) | **Built (012)**; the site is not online |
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
title: Pocket Habit, who writes what (scope: built in Loop 011 for RC5, installed 2026-12-17, not yet checked on the reader) · Last reviewed: 2026-12-17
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

## Web portal on the reader (specified and host-tested, Loops 014 and 016)

The portal is the owner's own way in, from a browser on the same Wi-Fi: a third door next to the reader's screens and the agents' MCP. It is specified in five documents ([overview and constraints](docs/web-portal.md), [API](docs/web-portal-api.md), [security](docs/web-portal-security.md), [data](docs/web-portal-data.md), [exchange format](docs/exchange-format.md)); its core is built as a library and its page as one file. **No firmware file uses them yet.**

```mermaid
---
title: The portal's layers and who hosts them (scope: lib/pb_portal and its page, built and tested on a computer in Loops 014 and 016, firmware host not built) · Last reviewed: 2026-12-17
---
flowchart TD
  page["The page, portal.html, in a browser: built"]
  hubc["Pocket Hub as a program: its side is not built"]
  subgraph hosts["Who feeds it a parsed request"]
    sim["tools/pbsim over HTTPS: built"]
    tests["test_portal and the fixtures: built"]
    fw["PocketBrainService on the reader: not built"]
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
  routes --> idle["IdleStop: stops the server after 15 quiet minutes"]
```

Read it from the top: the page, or a program, talks to a host; the host hands the library a request it has already parsed; the request passes the guard, then the session, then a route; a write is checked before it reaches the card. Solid arrows are built and tested on a computer; the dotted arrows are the firmware integration, which waits for the owner's go, and the Pocket Hub's own client, which is that stream's work.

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
