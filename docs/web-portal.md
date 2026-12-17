# Web portal on the reader: overview and constraints

> Loop 014 · Last reviewed: 2026-12-17
> A specification and a host-tested core. **Nothing here runs on the reader yet**: no firmware file changed in this loop, and no command was sent to the device.
> Each claim is marked **Established** (measured or read in the code, with its source), **Decided** (a design choice the owner confirmed on 2026-12-17, D-040 to D-045 in [DECISIONS.md](../DECISIONS.md); it may not be built yet), **Proposed** (a design choice waiting for the owner), **Hypothesis** (believed, not checked) or **Unknown**.

Companion documents: [API contract](web-portal-api.md) · [security](web-portal-security.md) · [data contract](web-portal-data.md).

## 1. What the portal is

Today the owner reaches the notes on the reader in two ways: on the reader's own screen, or by letting a paired AI agent in through MCP. The portal is a third way, **for the owner in person**: a page served by the reader itself, opened in the browser of a phone or a computer on the same Wi-Fi, to read, write, import and export notes, and to correct a Pocket Habit entry typed wrong on the small screen.

It keeps the promise of [VISION.md](../VISION.md): plain files, in the pocket, reachable only when the owner allows it. The portal answers only while the owner has opened it on the reader, only to the person who typed the code the reader shows, and it stops by itself.

What it is not: a cloud service, an account, a public address, a way to flash or update the reader, a second MCP. None of that is in the design.

```mermaid
---
title: Three doors to the same card (scope: Loop 014 design, the portal door is host-tested only) · Last reviewed: 2026-12-17
---
flowchart LR
  subgraph reader["Reader (ESP32-S3)"]
    screen["Screens and buttons"]
    https["HTTPS server, port 8765, one connection at a time"]
    mcp["/mcp and /pair: agents"]
    portal["/portal: the owner's browser"]
    card[("microSD card: Markdown notes")]
    screen --> card
    https --> mcp --> card
    https --> portal --> card
  end
  agent["Paired AI agent (bearer token)"] --> https
  browser["Owner's browser (code shown on the reader)"] --> https
  hub["Desktop Hub on the computer"] --> https
```

The diagram shows one server with two separate doors. An agent's token opens only `/mcp`; a portal session opens only `/portal`. The Desktop Hub (Loop 013, another work stream) can use either door: MCP as a paired agent, or the portal API as a program signed in with the same kind of code. Both doors end at the same files.

## 2. How a session goes (decided; the reader's screen and the page are not built)

1. On the reader the owner opens **Pocket Brain > Web portal**. The reader joins Wi-Fi, starts the server and shows an address, a QR code and an 8-character code, valid for 2 minutes.
2. On the phone or the computer the owner opens the address (or scans the QR code). The browser warns once that the reader's certificate is self-signed; see [security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question), this is the one real cost of the design.
3. The owner types the code. The page is now signed in: it lists notes, opens one, saves an edit, imports a file after checking it.
4. After 15 minutes without a request, or when the owner leaves the screen on the reader, the session ends and the server and Wi-Fi stop.

```mermaid
---
title: Signing in to the portal (scope: lib/pb_portal, replayed in test/fixtures/portal-api/01-browser-session.json) · Last reviewed: 2026-12-17
---
sequenceDiagram
  participant O as Owner at the reader
  participant R as Reader
  participant B as Browser
  O->>R: opens Web portal
  R-->>O: address, QR code, code valid 2 minutes
  B->>R: GET /portal
  R-->>B: the page, one file, strict policy
  B->>R: POST session/login with the code
  R-->>B: cookie the page cannot read, and a CSRF token
  B->>R: POST notes/list with cookie and CSRF token
  R-->>B: the notes
  Note over R,B: 15 minutes without a request ends the session and stops the server
```

The code proves that the person at the browser is the person holding the reader. The cookie then carries the session; the CSRF token proves each request comes from the portal's own page. Both are explained in the security document.

## 3. What Loop 014 delivered, and what it did not

| Piece | State | Where |
|---|---|---|
| Login code, one session at a time, idle and absolute expiry | **Established**: built, host-tested | `lib/pb_portal` `auth.hpp` |
| Idle stop of the server (15 min) | **Established** as a tested component; **not wired** into the firmware | `IdleStop` in `auth.hpp` |
| Request guard: Host, Origin, Sec-Fetch-Site; security headers; page policy with hashes | **Established**: built, host-tested, checked in headless Chromium | `guard.hpp` |
| Note check before any write (path, size, UTF-8, front matter, Pocket Habit kinds) | **Established**: built, host-tested | `note_check.hpp` |
| Routes: session, notes list/read/write, import check | **Established**: built, host-tested, driven by curl over pinned HTTPS against the simulator | `service.hpp`, `test/e2e/portal_e2e.sh` |
| Contract exchanges both sides can replay | **Established**: 6 files, 92 exchanges, no token in them | `test/fixtures/portal-api/` |
| The portal's own page (the real interface) | **Not built**. `test/e2e/portal_probe.html` is a test page that only signs in and lists notes | later loop |
| Firmware: screen, QR code, routing in `PocketBrainService`, page in flash | **Not built**, by the owner's order for this mission | later loop, after the owner's go |
| Habit summary, search, delete, move, export archive | **Specified**, not built | [API §7](web-portal-api.md#7-specified-not-built) |

## 4. Constraints of the reader

The reader is an ESP32-S3 with 16 MB of flash, 8 MB of PSRAM and a microSD card. The figures below come from the repository's own measurements and from the SDK the firmware is built with.

### 4.1 Flash

| Fact | Value | Status and source |
|---|---|---|
| RC5 firmware image | 5,738,624 bytes | **Established**: `STATUS.md` (firmware row), RC5 install of 2026-12-17 |
| Size gate the project keeps | 6,553,600 bytes (0x640000) | **Established**: `firmware/build.sh`; it is the size of an application slot in `partitions/x4pro-16MB.csv` |
| Room left under the gate | 814,976 bytes | **Established**: difference of the two |
| Portal core, compiled for the ESP32-S3 | 47,153 bytes of code in 4 object files | **Established**: `xtensa-esp-elf-g++ 14.2.0 -Os` on `lib/pb_portal/src/*.cpp`, 2026-12-17; compile only, nothing linked or sent |
| Portal core once linked | at most about 47 KB | **Hypothesis**: the linker drops unused code and shares JSON code the firmware already has; the real figure needs a firmware build |
| The page, gzip, kept in flash | budget of 64 KB | in flash: **Decided** (§5, D-044); the 64 KB budget is **Proposed** |
| Total | about 111 KB, 13.6 % of the room left | **Hypothesis** until built |

The reader keeps its stock partition table (D-016), where the application slot is 0x7E0000 bytes (`docs/x4pro-flash-map.md`): the project's gate is the tighter of the two limits. The small stock `littlefs` partition (80 KB, subtype 0x83) is not ours and is not used.

### 4.2 RAM and TLS

| Fact | Value | Status and source |
|---|---|---|
| Internal RAM free with the server running (RC2.1) | 88 KB, largest block 47 KB | **Established**: read on the reader's Ready screen, `docs/pre-flash-readiness.md` §13 |
| Cost of one TLS handshake | about 45 KB of internal RAM | **Established**: §12 of the same document (the largest free block, 47 KB, is barely above it) |
| Held by one open TLS connection | about 33 KB (two record buffers) | **Hypothesis**: derived from the buffer size below, not measured |
| mbedTLS allocates from internal RAM only | `CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC=y` | **Established**: `sdkconfig` of the installed SDK (ESP-IDF v5.5) |
| TLS record buffers | 16,384 bytes each way, fixed | **Established**: `CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN=16384`; no variable or asymmetric buffer option is set |
| Connections served at once | 1 | **Established**: `max_open_sockets = 1` in `PocketBrainService.cpp` |
| PSRAM free | about 7.3 MB | **Established**: same Ready screen |
| One MCP call, network and TLS included | about 0.45 s on the reader | **Established**: `docs/pre-flash-readiness.md` §13, RC2.1 first run. That each call paid a full handshake is a **hypothesis**: the server does not keep connections open |

What follows for the portal:

- **One request at a time.** A browser normally opens six connections to a site. With one socket, a second connection waits or pushes the first one out (`lru_purge_enable`). So the page is **one file** (script and style inline, icon as `data:`), and its script sends requests **one after the other**, never side by side. **Established** as a design rule; the test page follows it. How Chrome, Firefox and Safari behave against the real reader when they open a speculative second connection is **Unknown** until tried on the device.
- **Each request pays a handshake** unless the connection is kept or resumed. `keep_alive_enable` is off today; TLS session tickets are compiled in (`CONFIG_MBEDTLS_SERVER_SSL_SESSION_TICKETS=y`) but not switched on in the server's configuration. **Proposed**: measure both on the reader before choosing; 0.45 s per click is usable but not pleasant.
- **A browser may spend two handshakes on one request.** Seen on 2026-12-17 in the simulator: with headless Chromium set to ignore the certificate error, each of its 5 requests was preceded by a handshake that the browser itself abandoned with a fatal alert; the 2 curl requests of the same run had none. **Established** as an observation (`make sim`, simulator log); the cause and the behaviour of a browser where a person accepted the warning are **unknown**. On the reader an abandoned handshake costs time and holds the only connection, so this is to be watched in the first trial.
- **Bodies live in PSRAM.** A write of a 64 KB note is a JSON body of up to 132 KB, parsed into about as much again. The service already makes `malloc` prefer PSRAM during a request (`PreferPsram`). **Hypothesis**: this is comfortable (under 0.5 MB against 7.3 MB free); to be measured.
- **Request headers.** The server refuses a request whose header lines together exceed `max_req_hdr_len`, 1,024 bytes as built (`CONFIG_HTTPD_MAX_REQ_HDR_LEN`), with status 431. **Established** from the ESP-IDF v5.5 source (`httpd_parse.c`: headers are received into one buffer limited to that size). Headless Chromium 159 sent between 448 and 765 bytes per request to the portal (**Established**: `test/e2e/portal_browser_probe.py`, 2026-12-17). That fits, with about 260 bytes to spare; Firefox, Safari and phone browsers were **not measured**. **Proposed**: set `max_req_hdr_len` to 2,048 when the portal goes into the firmware; it is a field of the server's configuration, the buffer grows only when a request needs it, and no SDK option has to change.
- **Headers the firmware passes on.** The service reads only an allow-list of request headers. The portal needs four more: `host`, `cookie`, `x-pb-csrf`, `sec-fetch-site`. The server sends at most 8 extra response headers per answer by default (`max_resp_headers`; the content type is set apart); the portal's answers carry at most 5. **Established** from the code; to be re-counted at integration.

### 4.3 The card

- Notes are files on a FAT card. Replacing a file is **not atomic** there: the reader writes `<name>.tmp`, removes the old file, renames (`HalNoteStore.cpp`). A power cut between the last two steps leaves only the `.tmp`. **Established** from the code.
- The portal therefore never replaces a note without first keeping the replaced version under `.pocketbrain/history/` ([data contract §5](web-portal-data.md#5-what-a-replace-keeps)), and reports a failure of that copy as a failure of the whole write. **Established** in `lib/pb_portal`, tested with a store that refuses writes.
- The portal must run the same `.tmp` recovery the Pocket Habit screen runs for the day note, for the note it is about to replace. **Proposed** for the firmware integration; today `HalNoteReplacer::recover` is called only for the day note.
- Listing is bounded: 4,000 notes per call to the store, as for MCP. A larger card is reported as `truncated`. **Established**.
- Card speed for a 64 KB write is **Unknown** (not measured on the reader).

### 4.4 Power and the screen

- Today the server runs as long as the Pocket Brain screen is open and keeps the reader awake; it has **no idle stop**. **Established** from `PocketBrainActivity.cpp`.
- **Decided** (D-042; the wiring in the firmware is not built): one idle timer for the whole server, 15 minutes, fed by a successful sign-in, by each request of a signed-in session, by each MCP call with a valid token and by a key press on the screen; when it runs out the server and Wi-Fi stop and the reader may sleep. Unauthenticated traffic does not feed it, so a scanner on the network cannot keep the reader awake. `IdleStop` and its use by `PortalService` are built and tested; the simulator shows the behaviour (`--idle-stop-s`).
- Pocket Habit and the server are never open together (they are different entries of the same menu). **Established**. So the portal cannot fight the Pocket Habit screen over the day note while both run; it can still replace a day note the screen will read later, which is the intended way to correct an entry.

## 5. Where the page lives

The page is one HTML file. Two places can hold it:

| | In the firmware (flash) | On the card |
|---|---|---|
| Changing it | needs a new firmware | copy a file |
| Trust | same as the firmware; its policy hash is fixed at build time | anyone who can write the card (including an agent with write permission, if the file were inside the notebook) can change what runs in the owner's browser with the owner's session |
| Cost | flash, about 64 KB | none |
| Works with an empty or missing card | yes | no |

**Decided** (D-044): the page ships in the firmware. A card copy is accepted only as a developer option and only if its SHA-256 matches a value the firmware knows. The owner first leaned toward "on the card if possible" for flash economy; the room left (815 KB) makes that economy unnecessary, and the trust difference is real. Asked on 2026-12-17, he agreed: « Pour la page dans le firmware, ça me convient. »

## 6. What the firmware integration will need

Listed so the next loop can be planned; none of it is done.

1. Copy `lib/pb_portal` into the firmware build (`firmware/build.sh` copies five libraries today).
2. In `PocketBrainService`: route paths under `/portal` to `PortalService`; pass `host`, `cookie`, `x-pb-csrf`, `sec-fetch-site`; raise `max_req_hdr_len`; fill the list of the reader's own names (`pocketbrain.local:8765` and its current IP address with the port).
3. A **Web portal** entry and screen: address, QR code with the code after `#`, the code in large type, a "disconnect" button, the time left.
4. A small addition to `MemoryEngine` so the search index follows a note the portal wrote (`NoteIndexer`), instead of rebuilding the index.
5. `.tmp` recovery before a replace; creation of `.pocketbrain/history/` by the store.
6. The page itself, gzip, with its policy hash computed at build time.
7. Measurements on the reader, each needing the owner's go: RAM during a 64 KB write, time per request with and without session tickets, behaviour of three browsers, header sizes of real browsers.

## 7. Working next to the Desktop Hub

The Desktop Hub (Loop 013, a work stream that runs in parallel) and this portal are built on separate branches and touch different files. They meet at one contract:

- A program signs in with `"transport": "bearer"` and then uses exactly the routes a browser uses ([API §3](web-portal-api.md#3-sessions)). There is no second API for the Hub.
- `test/fixtures/portal-api/*.json` is the shared truth: this repository's C++ test replays it against the real service, and a client in any language can replay it against a stub. `02-program-session.json` is the Hub's case.
- On a computer the Hub can do what a browser cannot: check the reader's certificate against its pin. That makes the Hub the verified path on a desktop; see [security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question).

## 8. Evidence

| Check | Result (2026-12-17, host only) |
|---|---|
| `make test` (ASan, UBSan) | 1,167 checks, 0 failures in six programs; `test_portal` alone: 469 checks, 6 fixtures, 92 exchanges replayed |
| Fixture replay detects a change | 4 deliberate changes to copies of the fixtures gave 8 failures |
| `make e2e` | the earlier agent script still passes against the changed simulator; `test/e2e/portal_e2e.sh`: 15 steps pass, curl over HTTPS pinned to the simulator's certificate, a real folder as the card |
| `test/e2e/portal_browser_probe.py` | 24 checks pass in headless Chromium 159 (optional tool, not in CI) |
| Device | not touched |

Full commands and figures are in `loops/014-report.json` and `devlog/loop-014.html`.

## 9. Try it in the simulator

No reader is needed. The simulator plays the reader on your computer, and your terminal plays its screen.

```sh
make sim SIM_ARGS="--portal-page test/e2e/portal_probe.html"
```

In the simulator's terminal, type `portal`. It prints a code and a link, as the reader's screen will show a code and a QR code:

```text
[device] Portal sign-in open for 120 s. Code: XXXX-XXXX
[device] QR payload: https://localhost:8765/portal#code=XXXX-XXXX
```

Open the link in a browser on the same computer. The browser warns about the certificate, because the simulator's certificate is self-signed, as the reader's is ([security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question)); accept it for this test. The page that opens is a **test page**, not the portal's page: it signs in with the code and lists the notes of `build/pbsim/card`. In the terminal, `portal-status` shows the session and `portal-off` ends it.

A program signs in the same way and gets a bearer token. With the pin the simulator prints when it starts:

```sh
PIN='sha256//<PIN printed by pbsim>'
curl -s -k --pinnedpubkey "$PIN" https://localhost:8765/portal/api/v1/session/login \
  -H 'Content-Type: application/json' -d '{"code":"<CODE>","transport":"bearer"}'
curl -s -k --pinnedpubkey "$PIN" https://localhost:8765/portal/api/v1/notes/list \
  -H 'Content-Type: application/json' -H 'Authorization: Bearer <TOKEN>' -d '{}'
```

`-k` only skips the certificate-authority check; `--pinnedpubkey` still refuses any certificate that is not the simulator's. Each `portal` gives a new code, good for one sign-in, and a new sign-in ends the session before it.
