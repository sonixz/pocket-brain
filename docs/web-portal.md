# Web portal on the reader: overview and constraints

> Loops 014, 016 and 022 · Last reviewed: 2026-12-18
> A specification, a host-tested core, the portal's own page tested on a computer against the simulator and, since Loop 022, **a firmware that contains all of it** (RC6, version 0.7.0: [rc6-firmware.md](rc6-firmware.md)). **That firmware was built and checked on a computer only. Nothing here has run on the reader**: no command was sent to the device in any of these loops.
> Each claim is marked **Established** (measured or read in the code, with its source), **Decided** (a design choice the owner confirmed on 2026-12-17, D-040 to D-045 in [DECISIONS.md](../DECISIONS.md); it may not be built yet), **Proposed** (a design choice waiting for the owner: D-046 to D-050), **Hypothesis** (believed, not checked) or **Unknown**.

Companion documents: [API contract](web-portal-api.md) · [security](web-portal-security.md) · [data contract](web-portal-data.md) · [exchange format](exchange-format.md), the archive the portal and the Pocket Hub both read and write.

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

## 2. How a session goes (decided; the page is built; the reader's screen is built since Loop 022 and was never seen on the panel)

1. On the reader the owner opens **Pocket Brain > Web portal**. The reader joins Wi-Fi, starts the server and shows an address, a QR code, an 8-character code valid for 2 minutes, and the fingerprint of its certificate.
2. On the phone or the computer the owner opens the address (or scans the QR code). The browser warns once that the reader's certificate is self-signed; see [security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question), this is the one real cost of the design.
3. The owner types the code. The page is now signed in: it lists notes, opens one, saves an edit, shows and corrects the Pocket Habit history, imports a file after showing what it would do, exports the notebook, and brings back a version that was replaced or removed.
4. The session ends when the owner leaves the Web portal screen or chooses Disconnect, and after 15 minutes without a request. The server and Wi-Fi stop when he leaves Pocket Brain, and by themselves after a quiet time that is the owner's setting on the reader: 15 minutes unless he chose a longer time or none (D-054, Loop 022a). The Web portal is one screen of Pocket Brain, next to the agents' screens, and all of them share the server (in the firmware since Loop 022).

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
  Note over R,B: 15 minutes without a request ends the session. The server stops after the owner's quiet time, 15 minutes by default
```

The code proves that the person at the browser is the person holding the reader. The cookie then carries the session; the CSRF token proves each request comes from the portal's own page. Both are explained in the security document.

## 3. What is built, and what is not

Everything marked built runs on a computer: in the host tests, in the simulator, and for the page in a headless browser. Since Loop 022 all of it is also compiled into the RC6 firmware image, which never ran on a reader (section 6).

| Piece | State | Where |
|---|---|---|
| Login code, one session at a time, idle and absolute expiry | **Established**: built, host-tested (Loop 014) | `lib/pb_portal` `auth.hpp` |
| Idle stop of the server (the owner's setting: 15 min by default, 30 min, 1 h, 2 h or none) | **Established** as a tested component; wired into the firmware in Loop 022 and made a setting in Loop 022a (D-054), **never run on a reader** | `IdleStop` and `kIdleStopChoices` in `auth.hpp`, `PocketBrainService`, `PocketBrainActivity` |
| Request guard: Host, Origin, Sec-Fetch-Site; security headers; page policy with hashes | **Established**: built, host-tested, checked in headless Chromium | `guard.hpp` |
| Note check before any write (path, size, UTF-8, front matter, Pocket Habit kinds) | **Established**: built, host-tested | `note_check.hpp` |
| Routes: session, notes list/read/write, import check | **Established**: built, host-tested, driven by curl over pinned HTTPS against the simulator | `service.hpp`, `test/e2e/portal_e2e.sh` |
| Routes: Pocket Habit history, one day, a correction rendered by the reader's own writer | **Established** (Loop 016), same tests | `service_habits.cpp` |
| Routes: remove a note to the trash, list and read kept versions | **Established** (Loop 016), same tests | `service_history.cpp` |
| Contract exchanges both sides can replay | **Established**: 8 files, 126 exchanges, no token in them | `test/fixtures/portal-api/` |
| **The portal's own page**: notes and editor, conflicts, Pocket Habit history and correction, import, export, kept versions, English and French | **Established** on a computer (Loop 016): its logic by 18 Node tests, the page itself by 89 checks in headless Chromium against the simulator. Other browsers and a real phone: **Unknown** | `lib/pb_portal/web/portal.html`, `test/web/`, `test/e2e/portal_page_test.py` |
| The exchange format, its reference tool and 22 example files | **Established** (Loop 016): the page and the tool give the same verdicts and write the same bytes | [exchange-format.md](exchange-format.md), `tools/pbexchange/`, `test/fixtures/exchange/` |
| Import and export in the Pocket Hub | **Not built here**: it belongs to the Hub's work stream, which gets the format, the tool and the examples | [exchange-format.md §9](exchange-format.md#9-for-the-pocket-hub) |
| Firmware: screen, QR code, routing in `PocketBrainService`, page in flash, removing a note on the card | **Built in Loop 022** on the owner's go of 2026-12-18: compiled into the RC6 image. The card store is tested on a computer against a stand-in card; the screen and the routing are compiled and read. **Never run on a reader** | section 6, [rc6-firmware.md](rc6-firmware.md) |
| Search, move, storage figures, emptying the trash | **Specified**, not built | [API §9](web-portal-api.md#9-specified-not-built) |

## 4. Constraints of the reader

The reader is an ESP32-S3 with 16 MB of flash, 8 MB of PSRAM and a microSD card. The figures below come from the repository's own measurements and from the SDK the firmware is built with.

### 4.1 Flash

| Fact | Value | Status and source |
|---|---|---|
| RC5 firmware image | 5,738,624 bytes | **Established**: `STATUS.md` (firmware row), RC5 install of 2026-12-17 |
| Size gate the project keeps | 6,553,600 bytes (0x640000) | **Established**: `firmware/build.sh`; it is the size of an application slot in `partitions/x4pro-16MB.csv` |
| Room left under the gate | 814,976 bytes | **Established**: difference of the two |
| Portal core, compiled for the ESP32-S3 | 104,372 bytes of code in 6 object files (47,153 in 4 files in Loop 014, before the Pocket Habit and kept-version routes) | **Established**: `xtensa-esp-elf-g++ 14.2.0 -Os` on `lib/pb_portal/src/*.cpp`, 2026-12-17; compile only, nothing linked or sent |
| Portal core once linked | at most about 104 KB | **Hypothesis**: each object file carries its own copy of the JSON code, which the linker shares with what the firmware already has; the real figure needs a firmware build and is expected lower |
| The page, gzip, kept in flash | 42,587 bytes (151,888 before gzip), under its budget of 64 KB | in flash: **Decided** (§5, D-044); the size is **Established** (`gzip -9` of `lib/pb_portal/web/portal.html`); the 64 KB budget is **Proposed** |
| Total | about 147 KB, 18 % of the room left | **Hypothesis** until built |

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
- **Request headers.** The server refuses a request whose header lines together exceed `max_req_hdr_len`, 1,024 bytes as built (`CONFIG_HTTPD_MAX_REQ_HDR_LEN`), with status 431. **Established** from the ESP-IDF v5.5 source (`httpd_parse.c`: headers are received into one buffer limited to that size). Headless Chromium 159 sent between 448 and 765 bytes per request to the portal (**Established**: `test/e2e/portal_browser_probe.py`, 2026-12-17). That fits, with about 260 bytes to spare; Firefox, Safari and phone browsers were **not measured**. **Built in Loop 022**: the firmware sets `max_req_hdr_len` to 2,048; it is a field of the server's configuration, the buffer grows only when a request needs it, and no SDK option changed. Whether 2,048 is enough for every browser is **unknown** until tried.
- **Headers the firmware passes on.** The service reads only an allow-list of request headers. The portal needs four more: `host`, `cookie`, `x-pb-csrf`, `sec-fetch-site`; the firmware passes them since Loop 022. The server sends at most 8 extra response headers per answer by default (`max_resp_headers`; the content type is set apart); the portal's answers carry at most 5 (the four security headers and one of `Content-Encoding`, `Set-Cookie`, `Retry-After`, `Allow`, `WWW-Authenticate`). **Established** from the code, counted again at integration.

### 4.3 The card

- Notes are files on a FAT card. Replacing a file is **not atomic** there: the reader writes `<name>.tmp`, removes the old file, renames (`HalNoteStore.cpp`). A power cut between the last two steps leaves only the `.tmp`. **Established** from the code.
- The portal therefore never replaces a note without first keeping the replaced version under `.pocketbrain/history/` ([data contract §5](web-portal-data.md#5-what-a-replace-keeps)), and reports a failure of that copy as a failure of the whole write. **Established** in `lib/pb_portal`, tested with a store that refuses writes.
- A note left under its temporary name must come back by itself. **Built in Loop 022** (D-056), wider than first planned: the firmware's store puts such a note back when it lists a folder, and for the one path when it reads or creates a note. Recovery only before a replace would not do: a note that is not listed cannot be opened to be replaced. A note being created now has its own temporary suffix (`.part`), so a half-written new note is never taken for a whole one. **Not run on a reader.** The store's own file is tested on a computer since Loop 022 (`test/host/test_hal_note_store.cpp`): it is compiled against a stand-in for the card that cuts the power after each step of a replace, a create and a remove, and that can be full. After every cut the note is whole, the old text or the new one. The stand-in is not SdFat and not a card: what a real card does at a cut stays to be seen.
- Listing is bounded: 4,000 notes per call to the store, as for MCP. A larger card is reported as `truncated`. **Established**.
- Card speed for a 64 KB write is **Unknown** (not measured on the reader).

### 4.4 Power and the screen

- Up to RC5 the server runs as long as the Pocket Brain screen is open and keeps the reader awake; it has **no idle stop**. **Established** from RC5's `PocketBrainActivity.cpp`. RC6 adds the stop below.
- **Decided** (D-042), **wired into the firmware in Loop 022** (D-054, not run on a reader): one idle timer for the whole server, fed by a successful sign-in, by each request of a signed-in session, by each MCP call with a valid token and by a key press on the screen; when it runs out the Pocket Brain screen closes as when the owner leaves it: the server and Wi-Fi stop and the reader may sleep. Unauthenticated traffic does not feed it, so a scanner on the network cannot keep the reader awake. `IdleStop` and its use by `PortalService` are built and tested; the simulator shows the behaviour (`--idle-stop-s`).
- **Since Loop 022a the length of that quiet time is the owner's setting** (D-054: his direction of 2026-12-18; the details are proposed): 15 minutes by default, or 30 minutes, 1 hour, 2 hours, or none, which is RC5's rule. It is kept in the reader's NVS and changed only from the Ready screen's menu; no request through either door can change it. The browser's session keeps its own 15 minutes (D-042). An agent is told the rule of the moment in MCP's `instructions`. On the simulator: `--idle-stop-minutes N` at start, `idle <minutes>` while it runs, `idle` to see it.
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

### How the page is made

**Proposed** as D-046; built in Loop 016.

- **One file written by hand**, `lib/pb_portal/web/portal.html`: one style, one script, no library, no build step, no image file. What is in the repository is what the reader will serve, so the policy's hashes are those of a file a person can read.
- **Its logic is tested from that same file.** The script starts with a part that needs no browser (archives, SHA-256, paths, the import plan, the Pocket Habit tables and forms, the texts). `test/web/portal_logic.test.js` takes it out of the page and runs it with Node's own test runner; nothing is installed. The rest draws the screens and is tested in a browser.
- **English and French**, chosen from the browser's language and changed with one button. Every text has both, and a test fails when one is missing or unused.
- **It works on a phone**: one column under 860 px, checked at 390 px wide.
- **It asks the reader one thing at a time**, because the reader serves one connection at a time, and shows what it is waiting for.
- **Why not a framework**: a build step would put between the repository and the reader a file nobody reads, and tools the firmware build does not have. The cost is a long file (about 2,350 lines); the limit is that the page shows a note as its Markdown source, with no rendered view.

## 6. The firmware integration (Loop 022)

Built in Loop 022 as firmware 0.7.0 (RC6). **Compiled and checked on a computer; never run on a reader.** The audit of the build, its sizes and its release folder are in [rc6-firmware.md](rc6-firmware.md).

| What section 6 asked for | State after Loop 022 | Where |
|---|---|---|
| Copy `lib/pb_portal` into the firmware build | **Built** | `firmware/build.sh` |
| Route `/portal` to `PortalService`; pass `host`, `cookie`, `x-pb-csrf`, `sec-fetch-site`; raise `max_req_hdr_len`; the reader's own names | **Built**: 2,048 bytes of headers; the names are `pocketbrain.local:8765` and the reader's IP address with the port; each door has its own body limit | `PocketBrainService.cpp` |
| A Web portal entry and screen | **Built** (D-053): code in large type, address, QR code with the code after `#`, the certificate's SHA-256 fingerprint to compare with the browser's (D-041), « not for a public Wi-Fi », sign-in status, minutes left, new code, disconnect; leaving the screen closes the code and signs the browser out (D-042). English and French | `PocketBrainActivity.cpp`, `patches/0003` |
| The search index follows a note the portal wrote | **Built and host-tested**: `MemoryEngine::note_written` and `note_removed`, one note at a time; after each write, restore and delete the search answers what a full rebuild answers | `lib/pb_memory`, `engine_indexer.hpp`, `test_memory`, `test_portal` |
| `.tmp` recovery; the history and trash folders; a remover for the card | **Built** (D-056): recovery in list, read and create; folders made on first use; `HalNoteRemover`. `-DPB_PORTAL_TRASH=0` builds a portal without the trash | `HalNoteStore.cpp` |
| The page, gzip, with its policy hashes | **Built and tested** (D-052): the committed gzip file is checked against the page, then embedded with the two hashes; the image contains those bytes once; the simulator serves them and the browser test passes against them | `tools/pbportal/embed_page.py`, `make portal-page-firmware` |
| The idle stop (D-042), its length a setting on the reader (D-054) | **Built** (Loops 022 and 022a) | `PocketBrainService.cpp`, `PocketBrainActivity.cpp` |
| Measurements on the reader | **Not done**: each needs the owner's go. RAM with the portal open and during a 64 KB write, time per request, three browsers, header sizes of real browsers, the screen's layout, a power cut during a replace | [rc6-firmware.md](rc6-firmware.md) §10 |

What the integration did **not** do: keep connections open or switch TLS session tickets on (each request still pays a handshake; to be measured first), change any SDK option or partition, or change the image's app description (D-055).

## 7. Working next to the Desktop Hub

The Desktop Hub (Loop 013, a work stream that runs in parallel) and this portal are built on separate branches and touch different files. They meet at one contract:

- A program signs in with `"transport": "bearer"` and then uses exactly the routes a browser uses ([API §3](web-portal-api.md#3-sessions)). There is no second API for the Hub.
- `test/fixtures/portal-api/*.json` is the shared truth: this repository's C++ test replays it against the real service, and a client in any language can replay it against a stub. `02-program-session.json` is the Hub's case.
- On a computer the Hub can do what a browser cannot: check the reader's certificate against its pin. That makes the Hub the verified path on a desktop; see [security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question).
- **Import and export exist on both sides and exchange the same files.** The portal's page does them alone, in the browser, with no Hub. The Hub is to do them too, from the same contract: [exchange-format.md](exchange-format.md), with a reference tool (`tools/pbexchange/pbexchange.py`) and 22 example files with the verdict each must get (`test/fixtures/exchange/`). An archive made by one must be read by the other; the page's own test already checks that against the reference tool. The Hub's side is that stream's work and is **not built**.
- The Hub's files and branch are not touched from here.

## 8. Evidence

Loop 022, 2026-12-18, on a computer only: the portal inside the firmware image. The checks and their results are in [rc6-firmware.md](rc6-firmware.md) §9. In short:

- The image compiles, fits under the size gate and is the same bytes from two builds.
- The page bytes inside the image are the committed gzip file, which unpacks to `portal.html`.
- The same library and the same page bytes pass `make test`, `make e2e` (20 portal steps: step 19 on the embedded page, step 20 on the certificate's fingerprint) and the browser test (`make portal-page-firmware`, 90 checks).
- The firmware's card store passes a host test with simulated power cuts.
- **Nothing ran on a reader.** The server's wiring and the reader's screen were compiled and read.

Loop 016, 2026-12-17, on a computer only:

| Check | Result |
|---|---|
| `make test` (ASan, UBSan) | 1,504 checks, 0 failures in six programs; `test_portal` alone: 806 checks, 8 fixtures, 126 exchanges replayed, 37 paths of the exchange format checked against the reader's rule. Then 19 tests of the reference tool and 18 Node tests of the page's logic (seen with Node 20, 22 and 24) |
| Fixture replay detects a change | 5 deliberate changes to copies of the two new fixtures gave 5 failures |
| `make e2e` | the agent script still passes; `test/e2e/portal_e2e.sh`: 18 steps pass with curl over pinned HTTPS, the six new routes and the real page served byte for byte included |
| `make portal-page` (`test/e2e/portal_page_test.py`) | 89 checks pass in headless Chromium 159 against two simulators: sign-in by the link, edit, conflict, trash and restore, Pocket Habit correction, export checked by the reference tool and by Python's `zipfile`, round trip into an empty card, an archive packed by the reference tool, refused archives, French, 390 px wide, no request to another host, no console error. Optional tool, not in CI |
| This document's section 9, as written | `make sim` with the real page and the default folders, `portal` typed, the printed link opened in headless Chromium: signed in, the code gone from the address bar, an export downloaded and accepted by `pbexchange.py check` |
| `make lint`, `make format-check`, `make tidy`, `make scan`, `make site` | pass |
| GitHub Actions on the draft pull request | the first run **failed**: with Node 22 the page's logic tests did not start (`node --test` no longer walks a folder; the computer had Node 20). After the fix, the second run passes its four jobs, with the 18 logic tests run by Node 22.23.5 |
| `firmware/`, `hub/` and the libraries the firmware compiles | unchanged since Loop 014 (`git diff` is empty) |
| Other browsers, a real phone, the firmware, the reader | **not run** |

Loop 014, 2026-12-17, host only:

| Check | Result |
|---|---|
| `make test` (ASan, UBSan) | 1,167 checks, 0 failures in six programs; `test_portal` alone: 469 checks, 6 fixtures, 92 exchanges replayed |
| Fixture replay detects a change | 4 deliberate changes to copies of the fixtures gave 8 failures |
| `make e2e` | the earlier agent script still passes against the changed simulator; `test/e2e/portal_e2e.sh`: 15 steps pass, curl over HTTPS pinned to the simulator's certificate, a real folder as the card |
| `test/e2e/portal_browser_probe.py` | 24 checks pass in headless Chromium 159 (optional tool, not in CI) |
| Device | not touched |

Full commands and figures are in `loops/014-report.json`, `loops/016-report.json`, `loops/022-report.json`, `devlog/loop-014.html`, `devlog/loop-016.html` and `devlog/loop-022.html`.

## 9. Try it in the simulator

No reader is needed. The simulator plays the reader on your computer, and your terminal plays its screen.

```sh
make sim SIM_ARGS="--portal-page lib/pb_portal/web/portal.html"
```

In the simulator's terminal, type `portal`. It prints a code and a link, as the reader's screen will show a code and a QR code:

```text
[device] Portal sign-in open for 120 s. Code: XXXX-XXXX
[device] QR payload: https://localhost:8765/portal#code=XXXX-XXXX
```

Open the link in a browser on the same computer. The browser warns about the certificate, because the simulator's certificate is self-signed, as the reader's is ([security §2](web-portal-security.md#2-trusting-the-reader-the-certificate-question)); accept it for this test. The page that opens is **the portal's page**, signed in by the code in the link. Its notes are the files of `build/pbsim/card`: put a few `.md` files in `build/pbsim/card/Inbox/` first, or import some. In the terminal, `portal-status` shows the session and `portal-off` ends it.

What to try:

1. **Notes**: open one, change it, save. Change the same file on disk while it is open in the page, then save: the page refuses, shows both versions and lets you choose.
2. **Export**: download the notebook as a ZIP, open it with any ZIP program, and check it with `python3 tools/pbexchange/pbexchange.py check <file>`.
3. **Import**: give the page that ZIP again (every note is "already there"), or one of the files of `test/fixtures/exchange/` to see what it refuses and why.
4. **Pocket Habit**: with notes under `Areas/Habits/`, open a day, correct a value, look at the note the reader would write, save.
5. **Kept versions**: everything replaced or moved to the trash above is listed, and can be brought back.

A program signs in the same way and gets a bearer token. With the pin the simulator prints when it starts:

```sh
PIN='sha256//<PIN printed by pbsim>'
curl -s -k --pinnedpubkey "$PIN" https://localhost:8765/portal/api/v1/session/login \
  -H 'Content-Type: application/json' -d '{"code":"<CODE>","transport":"bearer"}'
curl -s -k --pinnedpubkey "$PIN" https://localhost:8765/portal/api/v1/notes/list \
  -H 'Content-Type: application/json' -H 'Authorization: Bearer <TOKEN>' -d '{}'
```

`-k` only skips the certificate-authority check; `--pinnedpubkey` still refuses any certificate that is not the simulator's. Each `portal` gives a new code, good for one sign-in, and a new sign-in ends the session before it.

The page's own tests: `bash test/web/run.sh` for its logic (part of `make test`; Node 20 or later), and `make portal-page PYTHON=<a Python that has Playwright>` for the page in headless Chromium (optional, not in CI).
