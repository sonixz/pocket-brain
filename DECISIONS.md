# Decisions · Pocket Brain

Status values: **confirmed** (by the owner), **proposed** (agent recommendation), **assumed** (default taken while the owner was away), **superseded**.

## D-001 · Public repository on GitHub — confirmed (2026-12-15)
- **Context:** open-source project run with Loop0.
- **Decision:** public repository `sonixz/pocket-brain`. "propriétaire confirme dépôt GitHub public pocket-brain" (owner, 2026-12-15).
- **Consequences:** strict `.gitignore`, a public-safety scan and redacted hardware documents. Private material lives in the owner's Second Brain or local backups.

## D-002 · MIT for original code — proposed (2026-12-15)
- **Context:** "MIT proposé pour code original; audit dépendances et notices obligatoire avant release" (owner's note, 2026-12-15).
- **Alternatives:** Apache-2.0 (patent grant, longer notices); GPLv3 (aligned with CrossPoint's combined binary).
- **Consequences:** the source stays MIT. A binary that links wolfSSL would be GPLv3 as a whole.

## D-003 · Stack: C++17 core tested on the host + PlatformIO/Arduino-ESP32 firmware — proposed (2026-12-15)
- **Context:** the owner asked for "Architecture C++/PlatformIO proposée". CrossPoint uses the same platform (pioarduino 55.03.311, Arduino framework).
- **Alternatives:** ESP-IDF directly (more control, less reuse); Rust on ESP32-C3 (safer memory, little e-ink ecosystem).
- **Why:** reuse of the e-ink drivers and the community stack. The core has no Arduino dependency, so it runs host tests in milliseconds.

## D-004 · No CrossPoint fork in Loop 001; reuse decision in Loop 002 — superseded by D-008 (2026-12-15)
- **Context:** CrossPoint and the FreeInk SDK are MIT, but CrossPoint's combined binary is GPLv3 (wolfSSL).
- **Options for Loop 002:** (a) fork CrossPoint and add a Notes mode; (b) start clean and depend on the FreeInk SDK for display and input; (c) contribute upstream.
- **Leaning:** (b), keeping the firmware permissive and free of wolfSSL. To be decided on evidence: RAM headroom, driver coverage of the confirmed model.

## D-005 · Target chip ESP32-C3 (Xteink X4/X3) — superseded by D-010 (2026-12-15)
- **Evidence:** Espressif USB-Serial/JTAG (303A:1001) seen on Windows. CrossPoint lists X4/X3 as ESP32-C3.
- **Revisit:** when the owner confirms the model, or after an authorised `get_security_info`.

## D-006 · Host checks via Makefile, not CMake — proposed
- **Why:** g++ and make are present everywhere. CMake is not installed. The core is small.
- **Revisit:** if the core grows beyond a handful of files or needs a Windows-native build.

## D-007 · Never burn eFuses, never enable secure boot or flash encryption from this project — proposed
- **Why:** these changes cannot be undone, and they can make the device impossible to reflash or restore. This is consistent with the owner's ban on "eFuse" actions without authorisation.

## D-008 · Reuse CrossPoint: fork it and add a Pocket Brain activity — confirmed direction, plan proposed (2026-12-15)
- **Context:** "conserver/réutiliser CrossPoint autant que possible" (owner, 2026-12-15). SD plugins cannot run native code, so an MCP server needs firmware changes.
- **Decision:** a separate fork of CrossPoint adds one activity and a few web routes; Pocket Brain code lives in its own MIT libraries (`pb_core`, `pb_mcp`), linked into the fork. Plan in [docs/crosspoint-integration.md](docs/crosspoint-integration.md).
- **Alternatives:** clean firmware on the FreeInk SDK (the Loop 001 leaning; more work, permissive binary); upstream contribution (depends on CrossPoint maintainers).
- **Consequences:** see D-009. Nothing is installed on the device without a new authorisation.

## D-009 · The fork's binary is GPLv3; Pocket Brain sources stay MIT — proposed (2026-12-15)
- **Context:** CrossPoint's combined binary is GPLv3 because it links wolfSSL.
- **Decision:** accept GPLv3 for the fork's firmware binary (full corresponding source with every release); keep this repository MIT.
- **Alternatives:** replace wolfSSL with mbedTLS in the fork (large change); stay off CrossPoint (contradicts D-008).
- **To confirm by the owner** together with D-002 (MIT).

## D-010 · Target: Xteink X4 Pro, ESP32-S3, 16 MB flash, 8 MB PSRAM — confirmed (2026-12-15)
- **Evidence:** owner confirmation of the model, and one authorised read-only `get_security_info` (redacted summary in [docs/hardware-audit.md](docs/hardware-audit.md)).
- **Consequences:** default PlatformIO env `x4pro`, same board profile and partition map as CrossPoint's `[env:x4pro]`. The ESP32-C3 env stays only as a portability check.

## D-011 · Serve MCP 2026-07-28 (stateless) and 2025-11-25 (legacy) on one endpoint — proposed (2026-12-15)
- **Context:** the latest MCP revision (2026-07-28) removes `initialize` and `ping` and adds `server/discover` and mandatory headers. Most coding agents still speak 2025-11-25 or 2025-06-18. The owner asked for "tools/list + ping authentifiés".
- **Decision:** a request whose `params._meta` carries `io.modelcontextprotocol/protocolVersion` is served statelessly with the header checks; otherwise legacy semantics apply (`initialize`, `ping`). No session ids are issued.
- **Why:** works with today's agents and with the newest spec; `ping` exists only in the legacy revision.

## D-012 · Per-agent static bearer tokens with device-confirmed pairing, not OAuth — proposed (2026-12-15)
- **Context:** MCP authorization is optional; when used it is OAuth 2.1. An e-reader cannot run an authorization server with a browser login.
- **Decision:** one random token per agent (`pbt_…`, 256 bits), read or read+write, stored as SHA-256 only, revocable on the device; obtained by a 2-minute pairing code shown as a QR code and approved on the device.
- **Alternatives:** OAuth 2.1 with a host-side authorization server (heavier, needs a computer); a single shared password (no revocation per agent).
- **Revisit:** if MCP clients require OAuth for remote servers, or for the tunnel path.

## D-013 · Plain HTTP on the LAN for V1, TLS with a pinned certificate next — superseded by D-018 to D-020 (2026-12-15)
- **Risk accepted for V1:** tokens and notes travel in clear on the home Wi-Fi. Mitigations: per-agent revocable tokens, read-only default, server on only while its screen is open, Origin check.
- **Next:** TLS on the device with mbedTLS and a certificate fingerprint in the pairing QR code, measured on the hardware. Details in [docs/security-tls-secrets.md](docs/security-tls-secrets.md).

## D-014 · Secure MCP Tunnel: official client on the computer first, native C++ client later — proposed (2026-12-15)
- **Evidence:** the wire protocol is public and documented for any language; OpenAI does not say whether embedded third-party clients are supported. A message-layer prototype is built and unit-tested; nothing was sent to OpenAI ([docs/secure-mcp-tunnel-study.md](docs/secure-mcp-tunnel-study.md)).
- **Decision:** validate the chain with `openai/tunnel-client` on the computer forwarding to the device's LAN endpoint; port to the device after the owner provides a test tunnel and a restricted key.

## D-015 · Firmware = pinned CrossPoint commit + patch series + overlay, in this repository — proposed (2026-12-15)
- **Context:** Loop 002 planned a separate GitHub fork (D-008). Loop 003 found that every Pocket Brain change to CrossPoint fits in three small patches: the menu row, its dispatch and the strings.
- **Decision:** keep a `firmware/` folder here with `crosspoint.lock`, `patches/`, `overlay/` and `build.sh`. CI builds it. The `firmware/` folder is GPL-3.0-or-later; the libraries stay MIT.
- **Why:** one repository and one deploy key; each CrossPoint change can be reviewed as a patch; moving to a newer CrossPoint is a deliberate, tested step.
- **Alternatives:** a GitHub fork (more repositories, harder to see what changed); upstream contribution (later, if CrossPoint wants it).
- **Who decided:** the agent, under the owner's autonomy directive; owner to confirm.

## D-016 · First install: app-only image at 0x10000, vendor bootloader and partition table kept — accepted (2026-12-16)
- **Evidence:** CrossPoint's README documents this exact X4 Pro install. The owner's otadata selects app0 at 0x10000. The image (5.6 MB, 5 620 608 B for RC1) fits both the stock slot (7.875 MB) and CrossPoint's slot (6.25 MB). The stock NVS is format v2, which ESP-IDF 5.5 opens. Details: [docs/x4pro-flash-map.md](docs/x4pro-flash-map.md).
- **Decision:** never write the bootloader, the partition table or otadata. The rollback is a full write of the owner's 16 MB backup.
- **Not done:** any write. The procedure and the pre-flash checklist come in Loop 005; the write itself needs the owner's separate authorisation.
- **Who decided:** proposed by the agent in Loop 003. Accepted by the owner on 2026-12-16, after a comparison with a full CrossPoint install (new bootloader and partition table): « Ouais, j'y vais avec tes recommandations ». Gate 1 had already proven the rollback.

## D-017 · Memory engine V1: bounded BM25 lexical search on the device — proposed (2026-12-15)
- **Decision:** `pb_memory` indexes title, tags (weight 3) and body of every PARA note. It has hard limits: 4 000 notes, 60 000 words, 32 KB of text per note. It serves `pb_memory_search`, `pb_read_note` and `pb_list_notes` (read) and `pb_capture_note` (write, indexed at once).
- **Why:** works offline with no model and fits in PSRAM. The owner allowed semantic search to come later without blocking the first firmware.
- **Alternatives:** embeddings computed on a computer or through an API (later, as an extra ranking signal); no search (agents would have to read every note).

## D-018 · The agent server and pairing screen ship together with TLS (Loop 004) — proposed (2026-12-15)
- **Context:** the owner wrote "TLS local (NE PAS exposer de jetons en clair)". A pairing code shown with no server behind it would mislead the owner.
- **Decision:** the Loop 003 device screen shows the memory index only. The MCP listener, pairing QR, approve/deny and token list are added in Loop 004 over HTTPS, with the certificate pinned in the QR code.
- **Supersedes:** D-013's "plain HTTP on the LAN for V1" for the device. The simulator stays on 127.0.0.1.

## D-019 · Device TLS: ESP-IDF `esp_https_server` with mbedTLS; host: the same mbedTLS 3.6.6 — proposed (2026-12-15)
- **Context:** the owner asked that no token travel in clear. CrossPoint links wolfSSL for its HTTPS client; ESP-IDF ships mbedTLS 3.6.6 with X.509 writing, P-256 and an HTTPS server.
- **Decision:** the device serves MCP with `esp_https_server` (TLS 1.2, ECDHE-ECDSA). Host builds fetch the mbedTLS 3.6.6 release archive, check its published SHA-256 and build it locally, so `pb_tls` runs the same code on both sides.
- **Alternatives:** wolfSSL (would touch CrossPoint's configuration); a TLS proxy on the computer (does not protect the Wi-Fi hop); OpenSSL on the host (different library from the device, and not installed here).

## D-020 · Trust = SPKI SHA-256 pin carried by the pairing QR code — proposed (2026-12-15)
- **Decision:** each device makes its own P-256 key and self-signed certificate. The pairing QR text carries `pin=` (SHA-256 of the public key). `tools/pb-pair.sh` pins every request to it, stores the token (mode 600) and the certificate for MCP clients that need a trust anchor.
- **Why:** no certificate authority, works offline on a LAN, and the pin reaches the computer through the owner, not through the network.
- **Consequences:** a new device identity means every agent pairs again. Node-based clients trust the saved certificate by name, so `pocketbrain.local` must resolve.

## D-021 · Device secrets in NVS namespace `pocketbrain`; token list written only when it changes — proposed (2026-12-15)
- **Decision:** identity key and certificate, and the token list (hashes only), live in NVS. The list is written when a token is added or revoked, not on every use (`last_used_ms` would otherwise wear the flash).
- **Known limit:** with flash encryption off (D-007), someone holding the device can read the key and the hashes. Documented in [docs/security-tls-secrets.md](docs/security-tls-secrets.md).

## D-022 · Failed-authentication back-off on `/mcp` and `/pair` — proposed (2026-12-15)
- **Decision:** per client address, 5 free failures, then 1 s doubling up to 5 minutes, answered with `429` and `Retry-After`; at most 32 tracked addresses.
- **Why:** guessing a 256-bit token is hopeless anyway; this keeps a noisy client from burning the device's CPU on TLS handshakes.

## D-023 · Reproducible firmware: fixed build date and path maps — proposed (2026-12-16)
- **Context:** two builds of the same sources gave different bytes. The causes were `__DATE__`/`__TIME__` in CrossPoint and the Arduino core, and the build paths carried in assert messages and debug info.
- **Decision:**
  - `SOURCE_DATE_EPOCH` is fixed in `firmware/crosspoint.lock`, and moved forward with each release candidate;
  - `-ffile-prefix-map` maps the work directory to `/crosspoint` and the PlatformIO home to `/platformio`;
  - CI builds twice in two directories and fails if the bytes differ.
- **Why:** anyone, including the owner, can check that the image written to the device comes from the published sources.
- **Alternatives:** the commit time as the build date (rejected: every documentation commit would change the image's hash); no check (rejected).

## D-024 · Index memory budget: 250 000 postings — proposed (2026-12-16)
- **Context:** `tools/pbbench` measured about 14 MB of heap for 4 000 notes of 300 words, more than the X4 Pro's 8 MB PSRAM. The firmware builds without exceptions, so a failed allocation would abort it.
- **Decision:** the index refuses notes beyond 250 000 postings (about 2 MB, up to 4 MB while vectors grow) and marks itself truncated.
- **Alternatives:** a compact posting format, or an index stored on the microSD. Both are possible later; neither was needed for RC1.

## D-025 · First device write is the restore test; RC1 only after it — proposed (2026-12-16)
- **Decision:**
  - The first write ever proposed is the owner's own backup written back over the whole flash, then verified.
  - The RC1 app-only write comes only after that works, with a second, separate authorisation.
  - The rollback is the same write as the restore test.
- **Why:** the restore path cannot be proven without a write. Writing identical bytes is the least risky write, and it proves the backup, the tool and the connection.

## D-026 · Restore from `x4-third.bin`; a read-only gate 0 comes before any write — proposed (2026-12-16)
- **Context:** the owner made three full reads. The second and the third are equal byte for byte. The first differs in 7 blocks, all in `nvs` and `littlefs`, because the stock reader ran in between ([docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §1). esptool has never reached this device from Windows; the backups were made with Web Serial.
- **Decision:**
  - The restore test and the rollback write `x4-third.bin`, confirmed by two reads and the device's latest known state. `x4-original.bin` is kept as history.
  - Before the restore test, gate 0: `flash-id` and `verify-flash` of `x4-third.bin`, from Windows with esptool 5.3.0, under its own authorisation. No write.
  - If `verify-flash` fails, the owner reads a fresh backup, and gate 0 is repeated; nothing is written over a mismatch.
- **Why:** gate 0 proves the tool, the port and the backup without writing a byte. Restoring the latest state avoids bringing back older Wi-Fi and reading data.
- **Alternatives:** restore `x4-original.bin` (older state, single read); skip gate 0 (the first contact of esptool with the device would be a write).
- **Who decided:** the agent, in Loop 006; owner to confirm. The restore image is now `x4-fourth.bin` (D-027).

## D-027 · Restore from `x4-fourth.bin`; gate 0 checks the system regions — accepted (2026-12-16)
- **Context:**
  - The device's full flash never matches a backup once the stock reader has run: it rewrites `nvs` (settings such as the sleep delay) and `littlefs` ([docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §9).
  - The fresh backup `x4-fourth.bin` matches the device in all six system regions: bootloader, partition table, otadata, app0, app1 and coredump.
- **Decision:**
  - The restore test and the rollback write `x4-fourth.bin`. It replaces `x4-third.bin` in D-026.
  - Gate 0 passes when the per-region `verify-flash` (digest only) matches the six system regions. Differences in `nvs` and `littlefs` are user data: a restore brings back the settings and data of the backup time.
  - The tool is esptool 5.3.0 in WSL, with the device attached by usbipd, as used in gate 0.
- **Why:** a full-image match would require the reader never to run between the backup and the check. The system regions are what a failed RC1 would need restored.
- **Alternatives:**
  - Read a backup and verify it without the reader ever running (impractical).
  - Keep `x4-third.bin`: its system regions are the same, but its data is older.
- **Who decided:** proposed by the agent in Loop 007a. Accepted by the owner in chat: « Oui, c'est bon. »

## D-028 · An AI archivist on the device, through an API call — direction accepted (2026-12-16), design pending
- **Context:** the owner wants the archivist inside Pocket Brain: « clairement go pour archivist ». The device cannot run a model, but it can call one over HTTPS.
- **Decision (direction):**
  - The device sends notes to a model API to classify them into PARA folders, tag them and compute vectors.
  - It applies the answer: move, tag, index.
  - Without a key or without internet, a rule-based archivist runs locally.
- **Conditions, to be settled in the design loop:**
  - A dedicated API key with a low spending limit. It is set over MCP by a write-scope agent, revocable, never in the repository, and only its last 4 characters are shown.
  - The provider is chosen by the owner (OpenAI or Anthropic).
  - The owner chooses which folders may leave the device.
- **Why:** it makes Pocket Brain useful on its own, the way Second Brain GD's archivist is.
- **Risk accepted with open eyes:** flash encryption is off (no eFuse, D-007), so anyone with USB access can read the key. That is why the key is dedicated, capped and revocable.
- **Alternatives:**
  - the AI outside the device, as a « brain » service over MCP: no key on the device, but it needs a computer;
  - rules only.
- **Who decided:** the owner, on the agent's options, 2026-12-16. The design comes before any code, after RC2.

## D-029 · Pocket Habit is a feature of Pocket Brain: a daily check-in saved as a note — accepted (2026-12-16)
- **Context:**
  - The owner brainstormed « Pocket Habit » (habit and well-being tracking) and thought of it as « une continuité de notre repo », available « à travers le MCP ».
  - His two idea notes in the Second Brain already ask for the same public repository, the existing MCP, no cloud and small concrete steps.
- **Decision:**
  - Pocket Habit is not a second product. A check-in is a small dated note under `Areas/Habits/<yyyy-mm>/`, with its values in the front matter. Storage, search, reading and MCP access are reused as they are.
  - First step (Loop 008): a check-in screen in the File Transfer menu. It asks five gauges from 1 to 10, each of which can be skipped: energy, sleep and recovery, mood, physical comfort and motivation. It writes one note and needs no Wi-Fi.
  - A skipped gauge is absent from the note. « Not recorded » is never stored as a number.
  - A transparent readiness score (0–100) is the mean of the answered gauges, shown only with at least 3 answers. It is subjective and never medical.
  - Health data needs its own permission: `habits`, granted at pairing. Without it, habit notes are left out of search and lists, and reading one is refused. The new tool `pb_habit_checkins` needs it.
- **Why:**
  - It stays inside the product: Pocket Brain is the owner's private memory, and a check-in is memory.
  - It is offline and needs no API key and no outgoing TLS, whose internal RAM margin is thin (§13 of the readiness document). That is why it comes before the archivist (D-028).
- **Alternatives:**
  - a separate product or repository: rejected, it drifts from the product;
  - a custom data file (JSON lines): rejected for V1, Markdown notes reuse search and MCP;
  - a permission-free design: rejected, sleep, pain or alcohol data must not reach every agent that reads notes.
- **Who decided:** the owner (« Ok go »), on the agent's proposal, 2026-12-16.
- **Next, after a two-week personal trial:** +1 habits during the day, 7/30/90-day graphs, then the personal avatar.

## D-030 · The next Pocket Habit interface is designed in a browser simulator first, in English first — accepted (2026-12-16)
- **Context:**
  - RC4's Pocket Habit screen works on the X4 Pro. The owner asked for much more: « il faut que ça soit un dashboard de vie », and a clearer way to log habits.
  - Each try on the device needs an install, with the owner present and an explicit go.
- **Decision:**
  - The interface is drawn and tried in `tools/pbmock`, one HTML file that keeps the reader's limits: 480 × 800 pixels in one bit, dithered greys, the reader's fonts, rectangular tap zones.
  - The simulator is the reference for the design. Screenshots are regenerated from it by a script.
  - The interface is bilingual. English is the primary language and French is available.
  - A morning routine and an evening routine ask one question per screen, with context, in a companion's voice.
  - Deep work and unwinding are logged as timed sessions. A deep work session ends with one satisfaction question.
- **Why:** the owner can try a design in minutes and correct it before any firmware is written. A wrong design costs an afternoon, not a release candidate.
- **Alternatives:**
  - iterate on the device: slow, and every write needs an authorisation;
  - static drawings: they cannot be tried;
  - extend `pbsim`: it is a terminal program with no screen.
- **Limits:** the simulator proves neither the refresh speed nor the touch-target sizes. Both are estimates until RC5.
- **Who decided:** the owner, 2026-12-16: « j'aime la maquette [...] On pourrait simuler, ça c'est intéressant » ; « bilingue, mais que l'anglais soit primary ». The routines and the sessions are his requests.

## D-031 · The indicators Pocket Habit records — partly decided (2026-12-16), the rest waits for the owner
- **Context:** the owner asked which indicators to record, from research on human well-being, « sans tomber dans la complexité ». The first proposal replaced the motivation gauge by calm. He answered the same evening.
- **Decided by the owner:**
  - **Motivation stays a gauge:** « Non, j'aimais la motivation. »
  - **Two sections, good habits and bad habits.** The bad habits are measured as a family and one by one.
  - **One alcohol entry is his own drink.** The screen converts it to standard drinks.
  - **Pain is quantified:** a place and a strength.
  - **Trends has a second view** with one dot per day.
  - **The priority of the day stays one of the good habits.** A list of work fronts set through an agent was proposed and refused: « le deep work, c'est le travail », and no to-do list. The evening asks whether the priority was kept.
  - **The same gesture on every tile:** one tap adds 10 minutes, or one. « Plus d'uniformité. »
  - **Social counts the good moments, and Family is a habit of its own.**
  - **The device works on its own:** « je veux pas trop rendre le device dépendant de Claude Code ». An agent adds text, settings and context, later if need be; daily logging and reading never wait for it.
- **Proposal for the rest** (details and sources in [docs/pocket-habit-indicators.md](docs/pocket-habit-indicators.md)):
  - **How I feel:** hours slept, six gauges from 1 to 10 (sleep, energy, mood, body, calm, motivation), pain (a place, then 0 to 10), and a rating of the day in the evening.
  - **Good habits:** deep work (minutes, and whether the session was satisfying), break, exercise, time outside, reading, family (yes or no), social (a count); strength when eight are shown.
  - **Bad habits:** alcohol, one habit under a label of the owner's choice, junk food, scrolling. The family measure is the days without any of them.
  - **On the Today page:** seven good habits, deep work as a wide tile, and four bad ones.
  - **Computed:** readiness as in D-029, from the gauges only; weekly totals next to a reference point from public guidance; the share of satisfying deep work sessions; where pain comes back.
- **What it changes in D-029:** five gauges become six (calm is added; sleep and body are reworded). One list of 8 habits becomes two families, up to 8 good and 4 bad.
- **Why:**
  - The WHO-5 index and the single-item wellness measures used in sport both ask about sleep, energy, mood and stress. Calm covers stress. Motivation is the owner's own signal: the days he wants to build, and the days he does not.
  - The 0 to 10 scale for pain is the one a consensus on pain trials names as a core measure.
  - Each added indicator has one published reason, or is the owner's request, and takes one tap.
  - Reference points are shown as context. They are never goals, scores or streaks, as the owner's notes ask.
- **Alternatives:**
  - five gauges, with calm in place of motivation: refused by the owner;
  - five gauges as in RC4: no stress, no sleep duration, no social connection and no look back at the day;
  - pain as a follow-up of a low body score only: the first mockup. It hides a pain on a day the body is rated 5 or more;
  - a validated questionnaire as it is (WHO-5): it covers two weeks, and its score is used for clinical screening. Pocket Habit is a journal.
- **Still to confirm:** yes, partly or no as the evening answer on the priority; yes or no for Family; +30 on deep work where the others add 10; calm as a sixth gauge; "days without" as the family measure; the list of habits and how many are on the Today page; the neutral mark against the previous period in Trends (Loop 009 chose no arrows).
- **Who decides:** the owner. Proposed by the agent in Loop 010; revised with his answers of 2026-12-16.

## D-032 · Pocket Habit on the device: one day note that is rewritten, and screens in a portable library — proposed (2026-12-17), built in Loop 011, installed with RC5 on 2026-12-17
- **Context:** on 2026-12-16 the owner asked for the Loop 010 design on his device: « Si on est rendu au RC5, let's go. Lance le RC5. » The simulator had no storage behind it, and RC4 could only add notes: one log note per entry.
- **Storage:**
  - **One day note** per day for the device's own entries: `Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-day.md`. It holds the habit values, the sessions, the session in progress and the answers of the routines. It is **rewritten** at each entry.
  - **Only the Pocket Habit screen can rewrite a note**, through a separate `NoteReplacer` interface. The MCP server is never given one: an agent still only adds notes.
  - **Check-ins stay one note each**, never changed. Their keys are those of RC4 with `calm` added, so RC4 notes are read as they are. The screens show the gauges in their own order: sleep, energy, mood, body, calm, motivation.
  - **Agents keep writing log notes.** The history of a day adds the day note and the log notes.
  - **A logged zero is kept apart from nothing logged.**
  - **Up to 12 habits**, each with a kind (good or bad) and, for minutes, the step of one tap. An RC4 config note is still read.
- **Screens:**
  - **A library, `lib/pb_ui`** (MIT, plain C++17). It draws through a `Canvas` interface, takes taps as coordinates and the time as an argument. The firmware activity only maps these to the reader.
  - **The same code runs on a computer:** `test_ui` drives it with taps on a card held in memory, and `tools/pbshots` draws every screen to an image with the reader's fonts.
  - **The interface texts live in the library**, generated from the simulator, in English and French. The reader's translation files keep only the menu entry.
  - **RC5 is what logs, RC6 is what reads.** RC5 has the Today page, the minutes sheet, sessions, both routines, the quick check-in and a plain Trends page. The dots view, the detail page, the Guide and the journal tab wait for RC6.
- **Why:**
  - Undo, one-tap adds and a session in progress need a state that changes. With add-only notes, ten taps would leave ten notes and Undo would need a note that cancels another.
  - One readable note per day is also what the owner opens on a computer: the day on one page.
  - An agent that cannot rewrite cannot damage a day, by mistake or through a prompt injection.
  - A screen that runs on a computer can be tested and looked at before an install. An install is a write to the device and needs the owner each time.
- **Alternatives:**
  - one log note per tap, as in RC4, and a cancelling note for Undo: many small files, slow to read back, and a history that is hard to read;
  - one file that only grows (a line per entry): not a note, and not readable as a day;
  - rewriting through the same store the MCP server uses: simpler, but it puts a rewrite within reach of every agent;
  - writing the screens straight against the reader's renderer, as in RC4: they could then only be seen on the device.
- **Costs:**
  - A rewrite is two steps on the card's file system (remove, then rename). A power cut between them is repaired when Pocket Habit opens.
  - The simulator and the library are two implementations of the same design. The texts are shared; the layout numbers were copied by hand.
  - `tools/pbshots` is labelled GPLv3, the cautious choice: it is built against the reader's font layout header (LGPLv3) and font tables. The libraries stay MIT.
- **Still to confirm by the owner:** the choices carried from D-031 that RC5 builds as proposed: calm as a sixth gauge, +30 on deep work, Family as yes or no, « yes, partly, no » for the priority, seven good habits by default.
- **Who decides:** the owner. He asked for RC5; the storage and the split into RC5 and RC6 were proposed and built by the agent in Loop 011.

## D-033 · The identity of the repository: one sentence, three ideas, the screen's own look — decided (2026-12-17): the owner chose the look and the sentence, then gave the go to merge and to put the site online; built in Loop 012
- **Context:** on 2026-12-17 the owner asked for « une bonne passe d'identité numérique sur notre repo » and wanted it « vraiment plus enjoué, plus clean, plus le fun ». The README still said release candidate 1 and « never run on a device », it had no image, and the GitHub About box held one line.
- **What is proposed (direction A, in [docs/brand.md](docs/brand.md)):**
  - **One sentence.** First proposed: *A second brain that fits in your pocket and never pings you.* Chosen by the owner: *Your life dashboard, in your pocket. No cloud, no pings.* (his answer is below).
  - **Three ideas, in this order:** your day (Pocket Habit), your notes (Markdown on the card), your AI (MCP, approved on the device).
  - **A voice:** short sentences, « you », one light line per screen, plain about the state of the project, serious about the risk of installing firmware.
  - **A look that is the screen's own:** the companion of the Today page as the mark, the panel's ink and paper, no accent colour, the panel's grey as a band, screens shown inside a line drawing of a reader.
  - **The README as a front page**, with the developer detail moved to [docs/development.md](docs/development.md).
  - **A site:** a landing page whose drawn reader holds the live simulator, assembled by `make site` ([docs/site.md](docs/site.md)).
- **Rules the images follow:**
  - Every screen shown is drawn by the code the firmware runs (`pbshots --demo`), and the caption says so. Nothing is called a photo.
  - **The public pages show a neutral list of habits to watch** (assumed, not confirmed): one of the four usual habits has a label that belongs to its user, and the owner has not said whether it may be shown in public. The demo replaces it by « Sweets » through the configuration the product already has. The firmware and the simulator in the repository are unchanged.
- **The typeface is in the repository.** The simulator asked Google Fonts for the Ubuntu typeface; a public page would have sent each visitor's address to another host. The font file is now in `tools/pbmock/fonts/`, unmodified, under the Ubuntu Font Licence 1.0. That licence counts a change of format as a modified version that must be renamed, so the file stays as Canonical distributes it (about 1 MB).
- **Alternatives:**
  - direction B, « plain ink »: no companion, the name in lower case, *Your day. Your notes. Your AI, when you say so.* It is kept in the templates (`BRAND_VARIANT=b`);
  - keeping Google Fonts: smaller, but against « no cloud »;
  - no font at all: the system font changes the widths, and the simulator stops looking like the reader;
  - a photo of the device as the front image: better, and there is none yet;
  - a mark unrelated to the screens: it would have to be invented and kept consistent by hand.
- **Costs:**
  - a 1 MB font file in the repository;
  - the companion is drawn in two places with the same numbers: `lib/pb_ui/src/painter.cpp` and `tools/brand/mark.py`;
  - the composed images depend on the browser that draws them; another version may differ by a few pixels;
  - the simulator on the site is the design prototype, one step ahead of the firmware. The pages say it.
- **Not done during the loop, on purpose:** no setting of the GitHub repository was changed (description, topics, website, social preview, Pages) before the owner's go, below. [VISION.md](VISION.md) is not edited. The texts are ready in [docs/brand.md](docs/brand.md).
- **Who decides:** the owner. He asked for the identity and agreed to be shown two directions.
- **The owner's answer, 2026-12-17:**
  - **The look and the mark:** « j'adore l'identité, j'adore ça », then « le petit avatar, là, j'adore ça ». He named no direction; the mark he praises is direction A's. Taken as his choice of direction A unless he says otherwise.
  - **The sentence:** he first asked « Je me demande si c'est vraiment un second brain ». The usual meaning of the words is a system to capture and find knowledge; what the device does every day is follow the day. Four sentences were shown to him ([docs/brand.md](docs/brand.md)); the agent recommended *A pocket companion that remembers your day and never pings you.* He chose the third: « Pour la bannière, […] pour le hero, j'aurais pris la troisième », that is *Your life dashboard, in your pocket. No cloud, no pings.* The name stays. The README, the site and the link-preview card carry it.
  - **The go:** he asked « T'es-tu capable de mettre le repo à jour? ». Offered four choices, he took « Tout mettre à jour »: merge pull requests #3 to #7 into `main`, apply the description and the 16 topics, turn GitHub Pages on and put the site online. That choice also said that the habit label stays as it is in the source code.
  - **Done the same day:** the five pull requests merged, one merge commit each; the description and the 16 topics applied; GitHub Pages on and the site online and checked ([docs/site.md](docs/site.md)).
  - **Still proposed, not answered:** the neutral habit label on the public pages and images, the website field and the link-preview image of the About box, the line for VISION.md.

## D-034 · Order of the RC6 and Desktop Hub work: the Hub first — order proposed (2026-12-17); « Hub first » and « no hardware action » decided by the owner
- **Context:** on 2026-12-17 the owner confirmed one repository for the firmware, the RC6 web portal, the Desktop Hub, the site and the documents (Brain note « décision d'architecture RC6 : monorepo et Desktop Hub »). A scoping session proposed eight independent missions (M1 documents, M2 shared core and API on `pbsim`, M3 import and export, M4 the portal's page, M5 the portal in the firmware, built only, M6 the Hub's base, M7 backup, restore and flash in the Hub, M8 the Hub's assistant). The owner then gave his go: « Priorité: première loop de développement du Desktop Hub, limitée à une base exécutable Windows/Linux […] sans flash réel, sans effacement, sans lecture/écriture eFuse, sans élévation de privilèges, sans restauration ni manipulation du périphérique. »
- **Decided by the owner:** the Hub first; in Loop 013 no action on the device and no executor that could reach it; the portal and the MCP chatbot later; no API key in the page; no merge or publication without a new go.
- **Proposed order (not confirmed):** Loop 013 = M6 with the groundwork of M7 and the Hub part of M1; then M7 against a fake flasher; a read-only USB listing; M2; M3; M4; M5 (built only); M8 last. The fixes of the open RC5 anomalies (BACKLOG item 16) make a separate firmware loop whenever the owner picks it.
- **Alternatives:** the portal first (the owner's first RC6 note): it needs firmware space (about 815 KB left after RC5) and a device install to be useful; the Hub's base is useful without touching the reader. The assistant first: it depends on the Hub's server and on a key-handling decision.
- **Consequences:** every later step that touches the reader (a real backup, restore or flash run from the Hub, the portal on the device) needs its own authorisation for that exact action, as for RC1 to RC5.

## D-035 · Pocket Hub is a Python standard-library server on 127.0.0.1 with a dry-run-only executor — proposed (2026-12-17), built in Loop 013
- **Context:** the Hub must run on Windows and Linux, be audited easily in a public repository, and later drive esptool, which is a Python program. The owner's rule for Loop 013: no hardware action and no effective hardware trigger.
- **Choice:**
  - Python 3.10+, standard library only at run time (`http.server`, `hashlib`, `secrets`); a plain HTML, CSS and JavaScript page with no framework and no request to another host.
  - The server binds the constant `127.0.0.1`, has no option to listen elsewhere, and on Windows takes the port exclusively.
  - A random key at every launch, given once in the printed link, then kept in an HttpOnly SameSite=Strict cookie; `Host` and `Origin` checks; JSON only for writes; a strict Content-Security-Policy.
  - Operations are data: a plan built from a request and a device, its id the SHA-256 of its canonical JSON, a phrase `<verb> <device> <4 hex>` to type, a 5-minute life, one run. Writes need the digest of a backup of the same device under 24 hours old, checked again at the last moment. Only `backup`, `restore` and `flash_app` exist.
  - A hash-chained journal of every event; in Loop 013 it lives in memory.
  - One executor, `DryRunExecutor`. A static test fails if the package imports a way to run programs, open a serial port or load native code.
- **Alternatives:**
  - Tauri or Electron with a Node or Rust back end: a real desktop window, but a toolchain and dependencies to audit, and esptool would still be called as a Python program.
  - FastAPI or Flask: comfortable, but dependencies for what the standard library already does on 127.0.0.1.
  - A command-line tool only: simpler, but the owner asked for a page with detection and status.
  - Binding `0.0.0.0` to use the Hub from a phone: refused; the reader's own portal (RC6) is the place for that.
- **Consequences:**
  - The Hub runs anywhere Python runs, with nothing to install; lint and type tools (`ruff`, `mypy`) are for developers only.
  - `http.server` is not a production server; it is enough for one person on 127.0.0.1, which is all the Hub is for.
  - Adding a real executor, a USB listing that opens anything, or the assistant's network calls each changes `test_safety.py` and needs its own decision.
  - Licences: esptool is GPLv2. Calling it as a separate program keeps the Hub's code MIT; shipping it inside a Hub package is a question for D-002 and D-009 before any release.

## D-036 · Pocket Hub's page is a dashboard with six sections that can say « simulation » or « unknown », never « real » — the sections and the SIMULATION / REAL DEVICE display are the owner's words (2026-12-17); the rest is proposed, built in Loop 015
- **Context:** the Loop 013 page was one column of plain text and a form. On 2026-12-17 the owner asked for « un dashboard nettement plus riche, distinctif, moderne et clairement marqué Pocket Brain », with « navigation structurée Accueil/Appareil/Firmware/Sauvegardes/Assistant/Paramètres, cartes d'état lisibles, onboarding, états vides et erreurs, accessibilité, affichage très explicite SIMULATION versus APPAREIL RÉEL ». His limits: « ne jamais faire croire que le X4 Pro est détecté quand le simulateur fonctionne », « ne pas inventer d'intégration USB ou IA opérationnelle; boutons non fonctionnels doivent être honnêtement désactivés ou explicitement indiqués à venir ».
- **Decided by the owner:** the six sections and their names; the explicit SIMULATION versus REAL DEVICE display; no pretended detection; no invented USB or AI integration; disabled or « coming » controls for what does not work.
- **Choice (proposed):**
  - Six sections, each with an address after the `#` sign, so Back, a bookmark and a reload work.
  - A strip that stays at the top of every section: `SIMULATION · Hardware actions are disabled in this version.` and, beside it, `REAL DEVICE · None. This version never looks at USB.`
  - One function decides the mode (`core.sourceMode`). It answers « simulation » only when the Hub reports a simulated device source **and** disabled hardware actions; anything else is « unknown »: the strip says so, every device is tagged « Unverified », no device name is shown as a fact on Home, and the rehearsals switch off. The page has no word for « real ».
  - Every value that comes from the simulation carries the tag « Simulated », and its card or drawn reader casts a checkerboard shadow.
  - What is not built is shown, disabled, with its reason next to it and tied to it for a screen reader: looking for a real reader, choosing a firmware file, the assistant's message box.
  - The first steps on Home tick from the Hub's journal (a plan made, a phrase confirmed, a dry run), never from a click.
  - The Hub stays the only judge. The page checks nothing: its hints describe what is typed, its limits come from `GET /api/rules`, and a refusal is shown beside the form with the Hub's own words quoted.
  - A Hub that stops answering, a key that is no longer valid, and a page opened without its key each have their own words, in view.
  - The page does not watch the Hub: it asks again on an action, on coming back to the tab, on changing section after five seconds, or on Refresh.
- **Alternatives:**
  - A switch « Simulation / Real device » with the second side disabled: it reads as a mode one could turn on. Refused; the real device is a line of text and a dashed card.
  - Asking the Hub every few seconds: the simulated readers change only when a scenario is chosen, so it would be motion with nothing to show. To revisit with a read-only USB listing.
  - Checking the digests and sizes in the page before sending: two judges that can disagree. Refused.
  - One long page with anchors: simpler, but the owner asked for a structured navigation and the rehearsal needs room.
- **Consequences:**
  - A later real device source must change `core.sourceMode`, its tests and this decision on purpose; until then a new value from the Hub can only make the page more careful.
  - The server gained one read-only address, `/api/rules`, a page for the missing key in place of one line of text, and four more files in its exact list; none can reach hardware (`test_safety.py` unchanged in what it forbids, and stricter for the page).
  - The Hub's sentences (plan steps, journal details, refusals) stay in English inside a French page, marked as English for a screen reader.

## D-037 · The Hub's page has no build step and no dependency, serves its own typeface, keeps its choices in its address, and speaks English and French — proposed (2026-12-17), built in Loop 015; the two languages are an assumption
- **Context:** D-035 chose a Hub that runs with Python alone and can be read in one sitting. The Loop 013 tests already forbid any reference to another host in the page, any key and any browser storage. The owner speaks French and the repository is in English.
- **Choice:**
  - Plain HTML, CSS and JavaScript modules, served as they are. `core.mjs` holds the reasoning and touches neither the page nor the network; `app.js` draws and is the only file that calls the Hub; `strings.mjs` holds French and the sentences built at run time.
  - The typeface is Ubuntu, served by the Hub from `web/fonts/`: the same file, byte for byte, that `tools/pbmock/fonts/` already holds (Ubuntu Font Licence 1.0, licence beside it). The Content-Security-Policy gains `font-src 'self'` and nothing else.
  - Language and appearance are read from the browser and the system, can be chosen in Settings, and are kept in the address (`#/home?lang=fr&theme=dark`). Nothing is stored in the browser.
  - English is the text of `index.html`; French replaces it at run time. A test fails if a sentence exists in one language only, or if a place to fill differs between the two.
  - Three layers of tests: the page as written (Python), its reasoning and words (Node's built-in runner, started by a Python test), the page running in Chromium (Playwright, optional).
  - The Hub is version 0.2.0.
- **Alternatives:**
  - A framework and a bundler (React, Vue, Svelte): a toolchain and hundreds of packages to audit for one local page, against D-035.
  - System fonts only: no file to carry, but the page would look different on Windows and Linux and lose the reader's own type.
  - Browser storage or a second cookie for the choices: forbidden by the existing guard test, and it leaves data behind.
  - One language: English only leaves the owner reading his own tool in a second language; French only breaks the repository's rule.
- **Consequences:**
  - 1 MB more in a checkout, none in the repository's history: git stores the font once.
  - About 190 sentences to keep in two languages; the tests hold the two lists together.
  - The reasoning tests need Node.js 20 or newer: skipped without it on a developer's machine, failing in CI. The CI job installs it explicitly.
  - The browser tests are not run in CI: they need a Chromium of about 150 MB. They ran on the developer's machine for this loop; a regression in what only a browser shows can pass CI.
  - `index.html` is 45 KB, `app.js` 37 KB, `strings.mjs` 34 KB, `style.css` 27 KB, `core.mjs` 13 KB: all read by hand, none minified.

## D-038 · Pocket Hub's look: the reader's ink and paper, a checkerboard for what is simulated, a dashed line for what is not built — proposed and built in Loop 015; **the style confirmed by the owner on 2026-12-17**, its display still to be worked on; not an official identity beyond what D-033 already decided
- **Context:** the owner asked for an « identité graphique Pocket Brain (logo/wordmark si assets déjà présents, sinon proposition originale sans prétendre qu'elle est officielle) », « en harmonie avec le site et le produit Pocket Habit ». D-033 gives a mark (the sprout face), five colours with no accent colour, the Ubuntu typeface, a drawn reader and the screen's checkerboard grey. It gives no wordmark and no icons.
- **Taken from D-033, unchanged:** the mark, with the same numbers as `docs/brand/mark-light.svg` (a test compares them); the colours and their dark counterparts from the site; the typeface; the reader drawn in lines; the voice (short sentences, « you », honest about the state, no hype).
- **Proposed here, and marked as proposed in [docs/brand.md](docs/brand.md):**
  - A lockup for the Hub: the mark, « Pocket Hub » in bold, and the line « Pocket Brain, on your computer ». It is set in type, not drawn: it is not a wordmark.
  - A grammar of three signs, none of them a colour. **Checkerboard = simulated** (the grey an e-ink screen makes from ink and paper, so the sign is the product's own). **Dashed = not built.** **Solid ink = real and working.**
  - Cards with a 3-pixel ink border and round corners; a simulated card casts a checkerboard shadow, the Hub's own card a solid one.
  - Twenty line icons drawn for this page, in the stroke of the mark.
  - The companion's other moods, with the numbers the reader's own code uses (`lib/pb_ui/src/painter.cpp`): asleep for the assistant that is not built, low on the page that has lost its key.
- **Alternatives:**
  - Green, amber and red for states: the usual dashboard, but D-033 has no accent colour, it fails for people who do not tell red from green, and the page would stop looking like the reader.
  - A component kit: fast, generic, and a dependency (D-037).
  - A photograph or a detailed drawing of the X4 Pro: it would suggest the Hub sees one.
- **Consequences:**
  - States are told apart by shape, pattern and words. Text contrast, computed from the colour tokens and measured on every text shown in a browser: at least 6.4 to 1 in the light theme and 6.7 to 1 in the dark one (WCAG AA asks 4.5).
  - The face is now drawn in three places with the same numbers: the reader's code, `tools/brand/mark.py` and the Hub's page. The page's copy of the mark is checked against the brand's file; the three moods are not.
  - **Confirmed by the owner (2026-12-17):** « J'aime le style, c'est bon. […] On va travailler un peu son affichage, tout, mais le style est là, tout est là. » A Hub of this branch had been started from his own terminal on Windows a few minutes before (port 8795); he also had the loop's screenshots. What he wants changed in the display is his to say; it can change without touching the logic.
  - His confirmation is about the Hub's page. It does not turn the lockup into a wordmark or anything here into an official mark: D-033 stays the identity.

## D-039 · Pocket Hub lists the real serial ports read-only, from the Windows registry, apart from the simulated bench — the read-only Windows detection is the owner's request (2026-12-17); the way it is built is proposed, built in Loop 017
- **Context:** the owner tested and approved the look of Pocket Hub 0.2.0 (D-038) and asked, on 2026-12-17: « détection USB réelle Windows en LECTURE SEULE (ports COM, VID/PID, identification prudente du X4 Pro), distinction claire réel/simulé, tests avec mocks et sans appareil, aucun flash/écriture/effacement ». D-035 kept the Hub on Python's standard library, and its safety test forbade `winreg` with everything else that could reach hardware. D-036 says the page never calls a simulated reader « real ».
- **Decided by the owner:** a real detection on Windows, read-only; COM ports and USB ids; a careful identification of the X4 Pro; a clear line between real and simulated; tests with stand-ins and no device; no flash, no write, no erase.
- **Choice (proposed):**
  - **The registry, read only.** `usb.py` reads `HARDWARE\DEVICEMAP\SERIALCOMM` (the COM ports that exist now, and their driver) and `SYSTEM\CurrentControlSet\Enum\USB\…\Device Parameters\PortName` (the USB ids behind each port), under `HKEY_LOCAL_MACHINE` with `KEY_READ`. `winreg` is now allowed in that one module and only with `OpenKey`, `EnumKey`, `EnumValue`, `QueryValueEx`, `HKEY_LOCAL_MACHINE`, `KEY_READ` and the key type; the safety test fails on anything else, on `open()` in that module and on a `\\.\` device path anywhere.
  - **No port is opened.** So nothing is sent to the reader, it is not reset (opening the ESP32-S3's USB port can toggle its reset lines), and the firmware and mode are shown as « not read ».
  - **Careful words.** `303A:1001` gives « Possibly your X4 Pro », never more: every ESP32-S3, C3 or C6 board shows those ids. Other ids give « an Espressif board », « a USB-to-serial adapter » or « another USB serial device »; a port with no USB ids is « Bluetooth », « built into this computer » or « cannot tie to USB ids ». When two different USB ids name the same port the Hub does not guess.
  - **No identifier kept.** Instance names under `Enum\USB` can be the reader's USB serial number (its MAC address on an ESP32-S3). They are read to walk the registry and never returned, kept, shown or logged; a port is named `usb-com5` from its COM number. Tests use made-up names and check none comes out.
  - **Apart from the bench.** The list has its own address (`GET /api/usb`), is read only when the owner presses « Look for a reader », and feeds only the « Your reader » card and the strip's REAL DEVICE line. The bench, the scenarios, `core.sourceMode` and the operations are unchanged: plans read the simulated bench only, so a real port is refused as `no_device` and never offered in a planner. Real ports carry the tag « Real · read-only » with an open dot, never the checkerboard.
  - **Windows only, on by default, `--no-usb` to switch it off.** Elsewhere the button is off and says why. The Hub becomes 0.3.0.
- **Alternatives:**
  - `pyserial`'s `list_ports`: well known and cross-platform, but a dependency against D-035, and its Windows part loads `setupapi` through `ctypes`, which the safety test forbids for good reason.
  - PowerShell `Get-PnpDevice` or WMI through a program: needs `subprocess`, forbidden; slower; and a second process to trust.
  - `ctypes` and SetupAPI directly: the most complete (it sees devices without a COM port too) but it opens native code to the whole package. Refused while a registry read answers the question.
  - Mixing real and simulated readers in one list, or one source per launch (`--usb` replacing the bench): both blur the line the owner asked for; the bench stays the place to rehearse.
  - Polling the list every few seconds: motion with little use, and more reads; the button is enough for now (D-036 kept this open).
  - Reading Linux's `/sys/class/tty`: simple and read-only, but not asked for in this loop; a later step.
- **Consequences:**
  - `test_safety.py` changes on purpose, as D-035 required: `winreg` leaves the forbidden list, with a narrower rule in its place.
  - What the list can say is limited by design: a reader in download mode and one running its firmware look the same, and a port held by another program is not seen. Knowing more means opening the port, which needs its own decision.
  - On the owner's computer (2026-12-17) the list showed COM1 (built in) and COM3 to COM6 (Bluetooth); the registry also held an old `303A:1001` entry for COM7, not listed because the reader was not plugged in. **Seen with the reader plugged in by the owner on 2026-12-17: COM7, `303A:1001`, « Possibly your X4 Pro », firmware not read, port closed.** On WSL, a reader attached with `usbipd` leaves Windows's list while attached.

> **Numbering (2026-12-17).** D-040 to D-050 belong to the reader's portal stream (another agent, pull request #10 and its successor). The Desktop Hub stream takes **D-060 to D-069** from Loop 018 on, so the two never collide.

## D-040 · The web portal is a third door on the reader's own HTTPS server, apart from MCP — confirmed by the owner (2026-12-17), core built and host-tested in Loop 014, not on the reader

D-036 to D-039 are left free for the Desktop Hub work stream, which runs in parallel.

- **Context:** on 2026-12-17 the owner asked for a light web portal served by the reader for RC6 (Brain note « RC6 : portail Web local et import/export »), then allowed a first mission limited to analysis, specification and host-tested parts with no action on the device. The reader already runs one HTTPS server for agents (`/mcp`, `/pair`), one connection at a time.
- **Choice:**
  - The portal lives under `/portal` on the same server, port and certificate. No second server, no second port.
  - It has its own code, `lib/pb_portal` (MIT, plain C++17, no Arduino), which owns no socket: it takes a parsed request and returns a response, like `lib/pb_mcp`.
  - **The two doors do not open each other.** An agent token is not a portal session; a portal session is not an agent token; `/mcp` keeps refusing every browser origin.
  - The API is JSON over `POST` under `/portal/api/v1/`; note paths travel in the body, never in the URL, because the reader logs the path of each request.
  - Before any login or session is looked at, a request must name the reader by one of its own names (`Host`), and, when a browser says where it comes from (`Origin`, `Sec-Fetch-Site`), come from the reader's own page.
- **Why:** one TLS connection already takes about 45 KB of an internal RAM whose largest free block is 47 KB; a second server is not affordable. Keeping the portal apart from MCP means a mistake in one cannot hand out the other's rights.
- **Alternatives:**
  - a second server on another port: needs RAM that is not there;
  - the portal as an MCP client in the page: gives a web page an agent token, and MCP has no session a person can end;
  - REST with the note path in the URL: the path would be logged.
- **Costs:** the firmware must route `/portal` and pass four more request headers; the request header limit should be raised from 1,024 to 2,048 bytes ([docs/web-portal.md](docs/web-portal.md) §4.2).
- **Who decided:** proposed and built by the agent of Loop 014 within the mission the owner allowed. It was not one of the five questions put to him; the five answers below all rest on it, and he closed them on 2026-12-17 with « Vas-y avec tes recommandations ». Taken as confirmed unless he says otherwise.

## D-041 · A browser reaches the reader over HTTPS with the self-signed certificate, warning included; the Desktop Hub is the verified path — confirmed by the owner (2026-12-17); nothing of it is on the reader

- **Context:** agents pin the reader's certificate from the pairing QR code (D-020). A browser cannot be given a pin: it shows a warning for a certificate no authority signed, and on the visit where the owner clicks through, a device in the middle of the Wi-Fi could stand in for the reader.
- **Choice:**
  - HTTPS only, with the certificate the reader already has. The owner accepts the browser's warning once per browser. The reader's screen shows the certificate's fingerprint for those who want to compare.
  - On a computer, the recommended path is the Desktop Hub, which can pin like an agent.
  - Installing the reader's certificate in a computer or phone is documented for those who want no warning.
- **Refused:**
  - plain HTTP: the code, the session and the notes would be readable by any device on the network, and browsers refuse `Secure` cookies on it;
  - a public certificate for a public name: it needs a domain and a service on the internet that the reader depends on, against « no cloud ».
- **Costs:** the first visit in a browser is not protected against a device in the middle. This risk is stated, not removed ([docs/web-portal-security.md](docs/web-portal-security.md) §2).
- **Who decided:** proposed by the agent of Loop 014 (question 1 of its report, which stated the cost above). Confirmed by the owner on 2026-12-17: « Oui, parfait pour l'avertissement du navigateur. »

## D-042 · Signing in to the portal: a code shown on the reader, one session at a time, ended by 15 quiet minutes — confirmed by the owner (2026-12-17), built and host-tested in Loop 014

- **Context:** the owner asked for a login by a temporary code and an automatic stop after inactivity, « about 15 minutes, to evaluate ».
- **Choice:**
  - No password. Opening the portal on the reader shows a code of 8 base32 characters, valid 2 minutes, one use, withdrawn after 5 wrong tries: the same form as the pairing code (D-012). Each session proves the person holds the reader.
  - The session token is 32 random bytes; the reader keeps only its SHA-256, in RAM, never in NVS.
  - A browser gets it in a cookie `__Host-pb_session` (`Secure`, `HttpOnly`, `SameSite=Strict`) and must also send a CSRF token in a header. A program (the Desktop Hub) asks for it as a bearer token.
  - **One session at a time**: a new sign-in ends the earlier one.
  - A session ends after 15 minutes without a request (asking for the status does not count), after 8 hours in any case, and when the owner leaves the portal on the reader.
  - The same 15 minutes stop the server and Wi-Fi. Only a sign-in, a request of a valid session, an agent call with a valid token or a key press counts as activity; anonymous traffic does not keep the reader awake.
- **Why:** nothing to remember or to store; a lost phone holds no lasting secret; a page left open cannot keep the reader awake.
- **Alternatives:** a password kept in NVS (one more secret to protect and to forget); approval on the reader for each sign-in as for agents (one more tap, and the code already proves presence); several sessions (each open TLS connection is RAM the reader does not have, and « who is signed in » stays simple with one).
- **Costs:** the owner types a code at each session; two browsers cannot be signed in together.
- **Who decided:** proposed by the agent of Loop 014 (questions 4 and 5 of its report). Confirmed by the owner on 2026-12-17: « 15 minutes d'inactivité, c'est parfait. » and « Une seule session à la fois ». He named the 15 minutes; the 8 hours and the 2-minute code were in the same question and come under his closing « Vas-y avec tes recommandations ».

## D-043 · The portal may replace a note, for the revision that was read, keeping the replaced version — confirmed by the owner (2026-12-17), built and host-tested in Loop 014; amends D-032

- **Context:** D-032 lets only the Pocket Habit screen rewrite a note, and only the day note; agents can only add. The owner wants to edit notes from a browser, and asked for a way to correct a habit entry typed wrong on the reader.
- **Choice:**
  - The portal is given the `NoteReplacer` that agents are denied. It is the owner in person, signed in with a code from the reader.
  - **The revision of a note is the SHA-256 of its bytes.** A replace must name the revision that was read; otherwise it is refused (409) and nothing is written. Creating never overwrites.
  - Before a replace, the present version is copied to `.pocketbrain/history/` on the card, outside the notebook; if the copy fails, nothing changes.
  - Writing bytes the card already holds is a success that writes nothing, so a request can be sent again after a lost answer.
  - **Every write is checked first** (`check_note`): path guard, size, strict UTF-8, no control character, front matter that parses; under `Areas/Habits/` the note must be the kind its name says, with the date of its name, read by Pocket Habit's own parsers.
- **Why:** a content hash needs no clock and no counter, both unreliable on this reader and its FAT card; it is checkable by anyone with `sha256sum`. Keeping the replaced version is the answer to « a wrong edit destroys a note » on a card with no atomic replace.
- **Alternatives:** one write lock shared by the screen, MCP and the web (the scoping session's first idea): it stops two writers at the same instant, not a stale edit made minutes later, which is the real case with a page; file dates as versions: FAT stores them to 2 seconds and the clock may be wrong; no replace at all in the portal: then it cannot edit, nor correct a day.
- **Costs:** the history folder grows until it is emptied (no route for that yet); the portal becomes a second writer of the day note, mitigated by the revision check and by the fact that Pocket Habit and the server are never open together.
- **Who decided:** proposed by the agent of Loop 014 (question 3 of its report, which named Pocket Habit notes). Confirmed by the owner on 2026-12-17: « Pour le point 3, vas-y avec tes recommandations, c'est parfait. »

## D-044 · A thin reader and a capable client: the page is one file in the firmware, and exports are built by the client — confirmed by the owner (2026-12-17); the test page of Loop 014 is not the product page

- **Context:** the owner leaned toward serving the web files from the card, because the application slot is 87.6 % full. Measured in Loop 014: 815 KB are left under the size gate, the portal's code compiles to 47 KB for the ESP32-S3, and a page fits in a 64 KB budget.
- **Choice:**
  - The page is **one HTML file** (script and style inline), kept in the firmware and served with a policy that names its script and style by their SHA-256. One file because the reader serves one connection at a time.
  - A copy on the card is a developer option only, accepted if its hash is one the firmware knows.
  - The reader sends notes and numbers. Charts, ZIP archives and CSV files are built by the client (the page, or the Desktop Hub); no export route exists.
- **Why:** a page on the card can be changed by whoever can write the card, and it runs in the owner's browser with the owner's session; the flash it would save is not needed. Building archives on the reader would hold them in RAM.
- **Alternatives:** the page on the card (the owner's lean): free flash, weaker trust; several files (HTML, CSS, script): several connections against a server that has one.
- **Costs:** changing the page needs a new firmware; about 111 KB of flash in all (estimate until a firmware build).
- **Who decided:** proposed by the agent of Loop 014 (question 2 of its report), against the owner's first lean toward the card. Confirmed by the owner on 2026-12-17: « Pour la page dans le firmware, ça me convient. »

## D-045 · One portal API for the browser and for the Desktop Hub, defined by documents and replayable exchanges — confirmed by the owner (2026-12-17), built in Loop 014

- **Context:** two work streams run side by side in separate worktrees: the Desktop Hub (Loop 013 and after) and the portal. They must not edit each other's files, and need one contract.
- **Choice:**
  - A program signs in with `"transport": "bearer"` and then uses the routes a browser uses. There is no second API.
  - The contract is [docs/web-portal-api.md](docs/web-portal-api.md) plus `test/fixtures/portal-api/*.json`: exchanges with no token in them, replayed against the real service on each `make test`, and replayable by a client in any language against its own stub.
  - The version is in the path (`/portal/api/v1/`); fields may be added within a version, a change of meaning makes a new one.
- **Alternatives:** an OpenAPI file (the scoping session's idea): a good addition later, generated from the same routes, but a description is not a test, and the fixtures are; a separate API for the Hub: two things to keep right.
- **Costs:** the fixtures must be kept in step with the document by hand.
- **Who decided:** proposed by the agent of Loop 014 (question 5 of its report); the Desktop Hub's work stream is the other party to the contract. Confirmed by the owner on 2026-12-17, in a dictated answer: « Une seule session à la fois, même en pays, je recommande. Vas-y avec tes recommandations. » The words « même en pays » are read as « même API », the second half of the question. Taken as his agreement unless he says otherwise.

## D-046 · The portal's page is one hand-written file with no build step, in English and French, and its logic is tested from that same file — proposed (2026-12-17), built and tested on a computer in Loop 016, not on the reader

- **Context:** D-044 decided that the page is one HTML file in the firmware, served under a policy that names its script and style by hash. On 2026-12-17 the owner gave the go to build and test that page on a computer: « construire et tester sur ordinateur l'interface portail ESP32 (notes, éditeur, import ET export, historique/correction Pocket Habit), sans toucher au firmware ni au lecteur ».
- **Choice:**
  - `lib/pb_portal/web/portal.html` is written by hand: one style, one script, no library, no framework, no build step, no image file. The file in the repository is the file the reader will serve.
  - The script begins with a part that needs no browser (archives, SHA-256, paths, the import plan, Pocket Habit tables and forms, the texts). `test/web/portal_logic.test.js` takes it out of the page and runs it with Node's own test runner, with nothing to install. `make test` runs it; without Node it is skipped with a visible line on a person's computer and fails in CI.
  - The page as a person uses it is tested in headless Chromium against the simulator (`test/e2e/portal_page_test.py`, `make portal-page`), an optional tool that CI does not run.
  - Every text exists in English and French; a test fails when one is missing or unused. The language follows the browser and one button changes it.
  - Text from a note, a path or the reader reaches the page as text nodes only. A note is shown as its Markdown source; there is no rendered view.
- **Why:** the policy's hash should be the hash of a file a person can read. A build step would add tools the firmware build does not have and a generated file nobody reads. The reader serves one connection at a time, so one file is also the fastest page.
- **Alternatives:** a framework with a bundler (smaller source files, a toolchain to keep and to trust); several source files joined by a script (still a build step); a Markdown renderer in the page (the largest risk of turning a note into markup, for a view the reader's own screen does not have either).
- **Costs:** one long file (about 2,350 lines, 42 KB once compressed, for a budget of 64 KB); no rendered Markdown; the browser test needs a Python with Playwright, which this repository does not install, so CI runs the logic tests and not the browser.
- **Who decides:** the owner. Built by the agent of Loop 016 inside the mission he allowed; nothing of it is in the firmware.

## D-047 · One exchange format for the portal and the Pocket Hub: `pocket-brain-export/1`, notes byte for byte and a manifest that vouches for them — proposed (2026-12-17), built for the portal in Loop 016; the Hub's side is not built

- **Context:** the owner asked for import and export « directement dans portail ESP32, indépendant du Pocket Hub, et également import/export dans Pocket Hub (à coordonner avec agent A, contrats de formats compatibles) ». D-044 already said the client builds the archive. Two programs in two languages must read each other's files.
- **Choice:**
  - An archive is a **ZIP** that holds each note at its own path, byte for byte, and a manifest `pocket-brain-export.json`: the format's name, whether the export is complete, and for each note its path, size and SHA-256. Notes left out are listed with a reason.
  - A second container, **one JSON file** with the same manifest and the notes' text inside, for programs that prefer it.
  - A ZIP **without** a manifest is still a backup and can be imported; the import then says the notes are not vouched for.
  - Kept simple on purpose: stored or deflate only; no encryption, no ZIP64, no split archive; at most 4,000 notes of 256 KB.
  - The contract is [docs/exchange-format.md](docs/exchange-format.md), a reference tool in Python with no dependency (`tools/pbexchange/pbexchange.py`: `check`, `list`, `pack`, `unpack`) and 22 example files with the verdict each must get (`test/fixtures/exchange/`). The page and the tool are tested against the same examples and must write the same bytes.
  - The Pocket Habit history can also be saved as a table (CSV or JSON, `pocket-brain-habits/1`): a report, not something to import.
- **Why:** unzip the file onto a card and the backup is restored, with no program of ours. The manifest lets either side prove that what it read is what the other wrote. Examples with expected verdicts are a contract both sides can run, as the API fixtures are (D-045).
- **Alternatives:** tar (no reader in a browser or on Windows without a tool); a format of our own (nothing else opens it); JSON only (not a backup a person can open); an encrypted archive (a password to lose; left to the place the file is kept).
- **Costs:** the archive is neither encrypted nor signed; the page carries its own small ZIP reader and writer, to be kept right by its tests; a browser holds the whole archive in memory.
- **Who decides:** the owner, and the Pocket Hub's work stream as the other party: its import and export are theirs to build, in `hub/`, which this stream does not touch.

## D-048 · An import shows what it would do before it writes, and never replaces a note that was not ticked and is not still the one it showed — proposed (2026-12-17), built and tested on a computer in Loop 016

- **Context:** the owner asked to « définir formats, validation, aperçu, sauvegarde, protections contre écrasement et permissions ». An import is the easiest way to destroy notes by the hundred.
- **Choice:**
  - **Preview first.** The page opens the file, checks it against its manifest, asks the reader about each note (`import/check`, which never writes) and lists every note as new, would replace, already there or refused, with the reason.
  - **Nothing replaces by default.** New notes are ticked. A note that would replace one is never ticked for the person.
  - **Still the one that was shown.** A ticked replacement is written with the revision the preview saw. If the note changed on the reader in between, it is left alone and reported.
  - **The replaced version is kept**, as for any replace (D-043).
  - **Pocket Habit notes need their own tick**: they change the history the reader shows.
  - Loose `.md` and `.json` files are accepted into a folder the person chooses.
  - What is refused is refused in words: a path that would leave the notebook, a note that is not the one the manifest lists, a file that is not text, an archive of a kind that is not supported.
  - An export is read back by the page before it is offered, and an export that could not read every note says so in the file and on the screen.
- **Why:** an import is safe when its worst outcome is a note left alone. Showing the plan lets the person, not the program, decide each replacement.
- **Alternatives:** replace everything and trust the kept versions (recoverable, and a surprise); a "merge" of two versions (nothing in Markdown says how); refuse any archive with one bad note (one bad file would block a whole backup).
- **Costs:** an import of many notes is one request a note for the check and one for the write, slow on the reader; replacing many notes means ticking them, or one "tick all" link.
- **Who decides:** the owner.

## D-049 · The portal removes a note by moving it to a trash on the card, shows the kept versions and can bring one back; it never erases — proposed (2026-12-17), built and host-tested in Loop 016; amends D-043

- **Context:** D-043 keeps every replaced version under `.pocketbrain/history/`, and said that nothing could list or read that folder except a person with the card in a computer. The owner asked for « sauvegarde » and « historique ». An editor also needs a way to remove a note, which no door had.
- **Choice:**
  - `notes/delete` needs the revision that was read. It copies the note to `.pocketbrain/trash/`, reads the copy back, and only then removes the note from the notebook. If the copy cannot be made or checked, the note stays.
  - `history/list` and `history/read` let the signed-in owner list and read the versions that were replaced or removed. They are the only routes that look outside the notebook, and they accept nothing but the id of a kept version.
  - **Restoring is an ordinary write** of the kept text to the note's path; it keeps in turn the version it replaces, and the kept version stays.
  - **No route erases**: not a kept version, not the trash.
  - The reader says what it can do (`features` in `GET session`): a reader whose storage cannot remove a note does not offer it, and the page hides the button.
- **Why:** a browser makes mistakes easy. With no way to erase, every mistake made through the portal can be undone through the portal. Agents see none of this: their door cannot list or read these folders, and their search forgets a removed note at once.
- **Alternatives:** a real delete (shorter, and the one unrecoverable action of the portal); keeping the folders unreadable as in D-043 (safe and useless without taking the card out); dates and a "last 30 days" rule (the card keeps no date the reader can trust).
- **Costs:** the two folders only grow, and nothing yet shows their size or empties them; the signed-in portal can now read two folders outside the notebook, a wider reach than D-043 gave it; the firmware's store has no remove today, so this part needs firmware work before it exists on the reader.
- **Who decides:** the owner. It widens what he confirmed in D-043, so it is his to confirm.

## D-050 · A Pocket Habit day is corrected through a form whose note is written by the reader's own code, shown before it is saved — proposed (2026-12-17), built and host-tested in Loop 016

- **Context:** the owner asked for « historique/correction Pocket Habit ». D-043 lets the portal replace a day note, and Loop 014 noted the danger of editing one as free text: Pocket Habit's readers drop a field they cannot read, so one misspelt line would silently lose a value.
- **Choice:**
  - The reader computes the history with its own Pocket Habit code (`habits/summary`, `habits/day`): the page draws what the reader's screens and the agents see, and parses nothing itself.
  - A correction is a **form**. The page sends the fields; the reader's own writer (`day_note_markdown`) makes the note and sends it back, having written nothing (`habits/day/render`). A value a habit cannot hold is refused there.
  - The page shows what changes, field by field, and the note's text. Saving it is the ordinary checked write: only for the version that was read, the replaced version kept.
  - Timed sessions are carried over unchanged. A check-in or a log noted by mistake is moved to the trash, not edited.
  - The history can be saved as a table (CSV or JSON).
- **Why:** one writer for one format. A day note made through the portal is, byte for byte, one the reader could have made, so the reader's screens keep reading it. The person sees the exact note before it replaces anything.
- **Alternatives:** editing the day note as text only (what Loop 014 allowed; still possible, for what the form does not cover); a writer in the page (a second implementation of the format, to keep in step for ever); routes that write a correction directly (a second way to write, with its own rules).
- **Costs:** one more request for each correction; sessions cannot be corrected in the form; a day note made in the portal carries `source: device`, the only value the writer has, so it cannot be told from one made on the reader except by its kept versions.
- **Who decides:** the owner.
## D-051 · RC6 is firmware 0.7.0: RC5 plus the web portal, tag `rc6`, may replace `rc5` — proposed (2026-12-18), built in Loop 022; **never run on a reader**

- **Context:** the owner asked on 2026-12-18 for « un artefact firmware RC6 installable et reproductible, avec manifeste de compatibilité, offsets, SHA-256 ». Until then RC6 was the name of the portal work, not of a firmware (D-068). Pocket Hub's tests already expected tag `rc6`, version `0.7.0`, `upgrade_from: ["rc5"]`.
- **Choice:**
  - RC6 is the RC5 firmware with `lib/pb_portal` added: same pinned CrossPoint and FreeInk SDK, same three patches, same partitions, same install (the app image at 0x10000, nothing else).
  - Its version is `0.7.0` (`lib/pb_mcp/include/pb/mcp/server.hpp`); its tag is `rc6`; its manifest says it may replace `rc5` and nothing else.
  - Its build date is 2026-12-18 (`PB_SOURCE_DATE_EPOCH=1797552000`), as the lock file asks for each release candidate.
  - The release folder is made by `firmware/release.sh rc6`, unchanged from the Hub stream except for its default tag.
- **Why:** one change at a time between two release candidates. Everything RC5 does is left as it is, so a fault found on the reader points at the portal.
- **Alternatives:** folding the RC5 anomalies of BACKLOG item 16 into RC6 (not done: they are not described well enough to fix, and they would mix two changes); a version `0.6.1` (refused: the portal is a new door, not a correction).
- **Costs:** RC6 can only replace RC5. A reader on an older release must go through RC5 first, or the owner must widen `upgrade_from` knowingly.
- *Added on 2026-12-18 (Loop 022a):* the image was rebuilt with D-054's setting. It keeps version `0.7.0` and tag `rc6`: the Loop 022 image (`928d8908…70ac07`) was never published or installed, and the new build takes its place. Two builds therefore carried that tag; the image's SHA-256 and the commit in its manifest tell them apart. Recorded as **assumed**.
- **Who decides:** the owner. Recorded as **assumed** in his absence: his message asks for the artifact, not for these exact values.

## D-052 · The page goes into the firmware as a committed gzip file; the build compresses nothing — proposed (2026-12-18), built in Loop 022

- **Context:** D-044 puts the page in the firmware. The firmware must be the same bytes on every computer (D-023), and what a compressor writes depends on the zlib installed (seen in Loop 016: the same archive packed by another zlib had other bytes).
- **Choice:**
  - `lib/pb_portal/web/portal.html.gz` is committed next to the page. `make portal-gzip` writes it again after the page changes.
  - `tools/pbportal/embed_page.py` (Python's standard library only) unpacks the committed file, compares it with the page byte for byte, computes the two hashes the page's policy names, and writes a C++ source file. A page changed without its gzip file stops the firmware build, the host build and the tests.
  - The firmware build and the host build compile that same file. The simulator can serve it (`--portal-page @firmware`), so the curl script and the browser test run against the bytes the reader will send.
- **Why:** the reader never needs a compressor, the image does not depend on the computer that builds it, and the policy hashes are those of a file a person can read in the repository.
- **Alternatives:** compressing at build time (refused: not reproducible across zlib versions); serving the page uncompressed (152 KB instead of 43 KB of flash, and three times longer to send over one TLS connection); a card copy (refused by D-044).
- **Costs:** a binary file in the repository (43 KB, rewritten at each change of the page); one more step to remember, which the tests enforce.
- **Who decides:** the owner. Recorded as **assumed**.

## D-053 · On the reader the portal is a state of the Pocket Brain screen: code in large type, QR code of the address, status, disconnect — proposed (2026-12-18), built in Loop 022; **never seen on a reader**

- **Context:** D-042 says a code shown on the reader signs a browser in. The reader has one server (D-040) and its Pocket Brain screen already shows the agents' pairing code.
- **Choice:**
  - Pocket Brain's menu gains **Web portal** next to « Pair an agent » and « Agents » (Left key on boards with keys).
  - The screen shows the one-time code in the largest font the build carries, written `K7QF-2MXA`; the address with the reader's IP; a QR code of that address with the code after `#`, which a browser never sends to a server; and short lines: scan or open the address, not on a public Wi-Fi; the code works once for two minutes; expect a certificate warning.
  - Under them, **the certificate's SHA-256 fingerprint**, as D-041 asks: 64 hexadecimal characters in groups of four, on two lines (four if two do not fit), the same value a browser shows in its certificate viewer. It is also shown once a browser is signed in.
  - *Added on 2026-12-18, before the release was built:* the first build of this loop showed no fingerprint. D-041, which the owner confirmed, says « the reader's screen shows the certificate's fingerprint for those who want to compare »; RC5's Ready screen shows only the start of the agents' pin, in another form, which no browser displays.
  - Once a browser is signed in the screen says so and shows the minutes left before the idle stop. A tap (or Confirm / Right) offers **New code** and **Disconnect**.
  - Leaving the screen ends the portal, as D-042 says: the code stops working and a browser that is signed in is signed out. « Disconnect » does the same and stays on the screen, ready for a new code. The 15 quiet minutes and the session's 8 hours end it too.
  - *Corrected on 2026-12-18, before the release was built:* the first build of this loop kept a signed-in browser signed in when the owner went back to the Ready screen. D-042, which the owner confirmed, says a session ends « when the owner leaves the portal on the reader »; the screen now does that.
  - The screen is drawn again only when what it says changes, at most once a minute while a browser is signed in.
  - *Added on 2026-12-18 (Loop 022a):* the Ready screen's menu gains « Automatic stop » and the Ready screen a line for it; with no automatic stop chosen, the Web portal screen says so instead of counting minutes (D-054).
- **Why:** the owner already knows this screen and its menu; one server means one place to see who is connected and to cut it.
- **Alternatives:** a separate menu row in CrossPoint (a fourth patch to its files, and a second server life cycle); showing the code on the Ready screen at all times (a code visible when nobody asked for it).
- **Costs:** the QR code carries the IP address, because many phones do not resolve `pocketbrain.local`; the certificate is made for that name, so the browser's warning also says the name does not match. The texts and the layout were checked by compiling only: how they fit the panel is **unknown**.
- **Who decides:** the owner.

## D-054 · The server's idle stop is a setting on the reader: 15 quiet minutes unless the owner chooses otherwise, up to no stop at all, which is what RC5 does — the direction is the owner's (2026-12-18); the details are proposed; built in Loop 022a, **never run on a reader**

- **Context:**
  - D-042, which the owner confirmed, decided one idle timer for the whole server and gave it 15 minutes. RC5 has none: the server and Wi-Fi run, and the reader stays awake, for as long as the Pocket Brain screen is open.
  - Loop 022 built the timer as one constant. That changed RC5's behaviour for agents, and it was recorded as **assumed**.
  - The owner's message of 2026-12-18, received as relayed text: « Pour D-054, recommandation : rendre le délai d'inactivité configurable avec valeur par défaut sécuritaire 15 min, documenter clairement impact sur clients MCP; ne change pas silencieusement les règles RC5 ni les décisions non approuvées. »
- **What is the owner's:** the quiet time is a setting; it is 15 minutes unless he chooses otherwise; what it means for MCP clients is written down plainly.
- **What is proposed (Loop 022a), and waits for him:**
  - **The choices:** 15 minutes, 30 minutes, 1 hour, 2 hours, or none. « None » is RC5's rule: the server runs until the owner leaves the screen. Nothing shorter than 15 minutes is offered.
  - **Where it is kept:** on the reader, in NVS, key `idle_min` of the namespace `pocketbrain`, next to the identity and the tokens. It is read when the screen opens. Nothing stored (a reader that comes from RC5), or a stored value that is not one of the choices: 15 minutes.
  - **Who can change it:** the person holding the reader, from the Ready screen's menu, « Automatic stop ». The list says under its title what the choice means for agents. **Neither door can change it:** the portal's service is handed only the right to say « somebody is at work » (`ActivitySink`), and MCP has no tool for it.
  - **When it applies:** at once. Choosing is itself activity, so the quiet time starts again.
  - **Where it shows:** a line on the Ready screen (« Automatic stop: 15 min », or « none »); on the Web portal screen the minutes left, or « none ».
  - **What an agent is told:** one sentence completes the `instructions` the server sends at `initialize` and at `server/discover`. It gives the time of the moment and says what to do when the server no longer answers.
  - **What does not change:**
    - what feeds the timer: a key press or a tap, a sign-in, each request of the signed-in browser, each agent call with a valid token; requests that prove nothing do not;
    - what happens when the time is up: the screen finishes, the server stops, the browser's session ends, Wi-Fi goes off, the reader restarts quietly to its home screen and may sleep;
    - the browser's session, which ends after its own 15 quiet minutes whatever the setting says (D-042).
- **For an agent, before and after:**

  | | RC5 (on the owner's reader) | Loop 022 (image `928d8908…`, replaced) | Loop 022a |
  |---|---|---|---|
  | The server stops by itself | never | after 15 quiet minutes, always | after the owner's setting: 15 minutes by default, 30, 60 or 120 minutes, or never |
  | An agent that calls less often than that | still finds the server, while the screen is open | finds no server | finds no server, unless the owner chose a longer time or none |
  | What the agent is told | nothing | nothing | the rule of the moment, in `instructions` |
  | To reach the reader again | the owner opens Pocket Brain | the same | the same; the token still works, nobody pairs again |
  | Who can change the rule | nobody | nobody (a constant) | the owner, on the reader's screen only |

- **Why:** the default keeps what D-042 says and what is safest for a reader left on a table: the server and Wi-Fi do not stay on. An owner whose agents work in long stretches chooses a longer time knowingly, on the reader, and can get RC5's rule back exactly. Telling the agent in `instructions` reaches the one reader that never opens this repository.
- **Alternatives:**
  - A constant chosen when the firmware is built (Loop 022): the owner would rebuild to change it.
  - A file on the card: the card is read and written on any computer; a rule about how long the server stays open belongs with the reader's secrets.
  - A setting in the portal's page or an MCP tool: a signed-in browser or an agent could then keep the reader awake for itself.
  - Stopping only the portal and keeping the agent server (two timers, and the reader still awake); a time for each agent (more to show and to explain than one line).
- **Costs:**
  - **By default RC6 still changes RC5's behaviour for agents**: after 15 quiet minutes the server is gone until the owner opens Pocket Brain again. It is now said on the screen, in the documents and to the agent, and the owner can undo it.
  - The first NVS key RC6 adds. Going back to RC5 leaves it in NVS, unread.
  - One more menu row, a list and a line on a screen nobody has seen on the panel.
  - On a board with keys the menu does not exist, so the setting cannot be reached and keeps its value; no such board is built today.
  - With « none » the reader stays awake with Wi-Fi on for as long as the screen is open, as in RC5.
- **Evidence (a computer only):** `test/host/test_portal.cpp` (`test_idle_stop_setting`: the choices, the default for fourteen values that are not offered, never due after a year, a change applied at once, the sentence; `test_service_session`: with « none » the browser's session still ends after 15 minutes; every contract fixture replayed leaves the quiet time as it was), `test/host/test_mcp.cpp` (`test_server_instructions`), `test/e2e/pbsim_e2e.sh` step 3b (a real `initialize` call before and after the owner changes the setting on the simulator). **Not shown:** the firmware's own wiring (NVS, menu, screen), which is compiled and read only.
- **Who decides:** the owner. **Received:** the direction quoted above. **Not received:** his word on the choices offered, on where the setting is kept and on the sentence; until then they are **proposed**.

## D-055 · RC6 keeps the image's app description as the SDK wrote it; the version is in the manifest and in the reader's own answers — proposed (2026-12-18), Loop 022

- **Context:** the Hub stream asked for « the portal's own version string in the image's app description » (`docs/rc6-readiness.md` §7). Every release so far carries the description of the prebuilt Arduino libraries: version `ee57070`, project `arduino-lib-builder`.
- **Choice:** not changed in RC6. The symbol can be replaced (it is weak in `libesp_app_format.a`, seen with `nm`), but the reader's bootloader reads that structure before it starts the application.
- **Why:** nothing of this loop can be tried on a reader. A wrong field in that structure could stop the reader from starting, for the gain of a text. RC6's image header and the text of its app description are byte for byte those of the control build of RC5, which the owner's reader starts; one field differs, as in every build: the SHA-256 of the build's ELF file.
- **What tells the version instead:** the manifest (`version: 0.7.0`, and the image's SHA-256); for a signed-in client, `firmware` in the portal's session answer; for a paired agent, `serverInfo.version` in MCP.
- **Alternatives:** replacing the description now, checked field by field against RC5's (possible later, once RC6 has started on the reader and a way back is at hand).
- **Costs:** Pocket Hub shows `ee57070` for every release.
- **Found while checking (2026-12-18):** the description already tells two builds apart. It holds the SHA-256 of the build's ELF file (32 bytes at offset 176 of the image), and that digest is the `firmware.elf` entry of the release's manifest and `SHA256SUMS`. Seen on the RC5 control build and on RC6. So the release on a reader can be told from the first bytes of `app0` in a backup, with nothing changed in the firmware. Pocket Hub does not read that field today.
- **Who decides:** the owner, with the Hub stream.

## D-056 · A note left under its temporary name by a power cut is put back wherever the card is read; a note being created has its own temporary name — proposed (2026-12-18), built in Loop 022; **never run on a reader**

- **Context:** on the card a replace is three steps: write `<note>.tmp`, remove the old note, rename (D-032). A cut between the last two leaves only the temporary file. Up to RC5 only the Pocket Habit screen looked for it, for the day's note. The portal can replace any note (D-043).
- **Choice:**
  - The store puts such a note back when it lists a folder (so at the start of the server and in the portal's list), and for the one path when it reads or creates a note. It never removes anything.
  - A note being **created** is written under `<note>.part`, not `.tmp`. A cut can leave that file half written, and there is no older note to tell: recovery never takes it for a note.
- **Why:** without this a note replaced through the portal could vanish from the notebook after a cut, and creating a note of the same name would then erase the only copy of the new text.
- **Alternatives:** recovery only before a replace, as first planned (not enough: a note that is not listed cannot be opened to be replaced); a journal file on the card (more to write and to get wrong).
- **Costs:** listing a folder can rename a file. A `.tmp` file left by a cut **under RC5** while a note was being created is taken for a whole note by RC6 and shown, cut short; the chance is small and nothing is lost. Temporary files left behind stay on the card until the same note is written again.
- **Evidence:** `test/host/test_hal_note_store.cpp` compiles the firmware's own `HalNoteStore.cpp` against a stand-in for the card (`test/host/fake_hal`) and cuts the power after 0, 1, 2… changes to the card during a replace, a create and a remove; it also fills the card. After each cut and a restart the note is whole (the old text or the new one), a half-written new note is never listed, and an acknowledged write is on the card. Eight deliberate faults put into the store, one at a time, were each caught. **Not shown:** what SdFat and a real card do at a cut (a rename or a removal done by half inside the file system).
- **Who decides:** the owner. Recorded as **assumed**.

## D-060 · A release of the firmware carries a manifest, `pocket-brain-firmware/1`, made and checked by Pocket Hub — the owner asked for « vérification SHA-256 et compatibilité matérielle » and an evaluation of « comment produire les fichiers firmware release et leur manifeste de compatibilité » (2026-12-17); the format is proposed, built in Loop 018
- **Context:**
  - `firmware/release.sh` already made a release folder: `firmware.bin`, `.elf`, `build-info.json`, the source bundle and `SHA256SUMS`.
  - Nothing in it said, in a form a program can check, which board the image is for, where it goes, or what it may replace.
  - No GitHub Release exists.
- **Choice (proposed):**
  - **The manifest.** A strict JSON manifest (`docs/firmware-releases.md` §2). It holds:
    - the tag, version and commits;
    - the image's size, SHA-256 and offset;
    - the hardware profile (board, chip, flash size, app offset, slot size);
    - the method, `app-only`, and the regions it keeps;
    - `upgrade_from`;
    - the list of files.
  - **How it is made.** `release.sh` makes it through `python -m pocket_hub release-manifest`, from the folder's own files and the image's own header. Then `SHA256SUMS` covers it, and `verify-release` checks the folder. A dirty trial gets none.
  - **Compatibility** means eight checks, all reported: board, chip (manifest and image header), flash, offset, fits (the Hub's own limit of 6 553 600 bytes, never the manifest's), method, kept regions. One profile exists, the X4 Pro's.
- **Alternatives:**
  - Reading `build-info.json` as it is: no hardware profile, no starting points, free-form install text.
  - Signatures (minisign, Sigstore): they prove who built the image, which SHA-256 does not. They also need a key to keep and a verifier in the Hub. Left for later: today the trust is in GitHub's HTTPS and in the owner publishing by hand.
  - ESP-IDF's own OTA image description only: it has no board or starting point.
- **Consequences:**
  - The CI job writes the manifest for `rc5` (`PB_RELEASE_UPGRADE_FROM=rc4`).
  - Checked on 2026-12-17, on a scratch copy of the real RC5 folder: 5 738 624 bytes, ESP32-S3, all checks pass.

## D-061 · Pocket Hub reads published GitHub Releases, read-only, and keeps only releases it verified — the catalogue and the safe download are the owner's request (2026-12-17); the way is proposed, built in Loop 018
- **Choice (proposed):**
  - **`releases.py`** is the only module allowed to reach the network. The safety test enforces it. It uses:
    - `urllib` over HTTPS, GET only, no token;
    - only `api.github.com`, `github.com`, `objects.githubusercontent.com` and `release-assets.githubusercontent.com`, redirects included;
    - size caps: list 512 KB, manifest 64 KB, image 6 553 600 bytes.
  - **Listing** happens on a click and is kept 5 minutes. It reads each release's manifest, never its image.
  - **Download** takes the manifest, `SHA256SUMS` and `firmware.bin` into a staging folder. It verifies them, then renames the folder into the per-user data folder. A failed release is deleted. Verified releases are checked again each time they are listed.
  - **Local builds** enter with `import-release` and are labelled « local build ».
  - **Launch options:** `--offline` shows the local releases only; `--data-dir` chooses the folder. The Hub becomes 0.4.0.
- **Alternatives:**
  - Bundling releases in the Hub.
  - A token, to see drafts: refused, a key the Hub would have to keep.
  - `requests`: a dependency against D-035.
- **Consequences:**
  - A draft release is invisible to the Hub. Publishing stays a human act (`docs/firmware-releases.md` §4).
  - Rate limit: 60 requests per hour without a token. Shown as a state.

## D-062 · The update assistant checks before it plans, and with a catalogue a `flash_app` plan names only a verified image — the assistant with « précontrôles, plan et confirmations explicites » is the owner's request (2026-12-17); the checks are proposed, built in Loop 018
- **Choice (proposed):**
  - **The checks.** `POST /api/update/check` returns eight checks, in a fixed order:
    - the reader is on the bench;
    - it runs its firmware;
    - ESP32-S3 with 16 MB;
    - the release is verified;
    - the release is compatible;
    - the reader's release is in `upgrade_from`;
    - it is not the same release;
    - a backup less than 24 hours old.
  - **The request.** Only when every check passes does it return the `flash_app` request. The page hands that request to the existing rehearsal, which still needs its phrase and runs dry.
  - **Plans.** With the catalogue on, `POST /api/plans` refuses a `flash_app` image that is not a verified local release (`image_not_verified`). A typed digest is no longer enough.
  - **A real port** has firmware « not read », so its upgrade path cannot pass: on purpose.
- **Alternatives:** a wizard that writes, which is out of scope; skipping the checks when the owner insists, refused.

## D-063 · The real RC5 → RC6 procedure through the Hub, in four phases — **approved by the owner on 2026-12-17** (« oui », asked phase by phase); nothing run, each phase still needs its own authorisation when it is run
- **Choice (proposed), in `docs/x4pro-update-procedure.md`:**
  - **Phases.** Four phases, each with its own authorisation:
    1. identify (`flash-id`);
    2. back up twice and compare, then `flashimg inspect` and `check-app`;
    3. write at 0x10000 and `verify-flash`;
    4. the owner looks at the reader.
  - **Rollbacks.** Two, also authorised one by one: RC5's app at 0x10000, or the full backup at 0x0.
  - **The executor.** A future `EsptoolExecutor`: fixed argument lists, five commands, one phase per plan and phrase.
- **Approved by the owner (2026-12-17):** the four phases and the two rollbacks as written. This approves the procedure, not its execution: opening the port, reading, writing or resetting still each need the owner's go for that exact phase, at that moment (CLAUDE.md).
- **Still open for the owner:**
  - native Windows esptool or WSL plus usbipd (D-027);
  - allowing `subprocess` in one module (a change to D-035);
  - whether to make the *release-draft* workflow.

## D-064 · esptool runs on native Windows for the Hub's real phases — decided by the owner (2026-12-17)
- **Context:** D-063 left open where esptool runs. Loop 007a (D-027) used WSL with usbipd. The Hub already lists the reader's COM port on Windows (D-039).
- **Decided by the owner:** native Windows.
- **Consequences:**
  - Install once with `py -m pip install esptool==5.3.0` (the version `docs/flash-procedure.md` established).
  - The Hub starts it as `python -m esptool`, a separate GPLv2 program, not shipped with the Hub.
  - usbipd is not needed. WSL stays possible by hand, but the Hub does not support it.
  - **Not yet tested on the owner's Windows**, not even `version`.

## D-065 · `subprocess` is allowed in one module, to run esptool's five commands — decided by the owner (2026-12-17); built in Loop 019
- **Decided by the owner:** « Oui, un seul module », to build the real executor, tested first against a fake esptool, without touching the reader.
- **Choice (proposed, built):**
  - **The module.** `hub/pocket_hub/esptool_exec.py` imports `subprocess` and calls only `subprocess.run` with an argument list and `shell=False`. It uses `flash-id`, `read-flash`, `write-flash`, `verify-flash` and `version`, and nothing typed by a person goes into an argument.
  - **What the tests forbid:** `subprocess` anywhere else, `shell=True`, `Popen`, and any string naming erase, eFuse, burn, write-mem, load-ram, `--force` or no-stub.
  - **The phases.** One phase per plan and phrase, from the terminal only:
    - `python -m pocket_hub hardware identify|backup|flash <tag> --port COMn`;
    - the port must be listed as « possibly your X4 Pro »;
    - `identify` is a new operation kind (read-only).
  - **The page stays a simulation.**
- **Alternatives:**
  - The page drives the real phases: more to get right (a real device on the bench, D-036 and D-039), so it is left for later.
  - Calling esptool as a Python library: it would load its code into the Hub's process, against D-035, and makes a licence question.
- **Consequences:**
  - D-035's « dry-run-only executor » becomes « dry run in the page; esptool in the terminal command, behind a typed phrase ».
  - Restore stays manual.

## D-067 · The page takes backups through the real executor, with a simulated reader and esptool — proposed (2026-12-17); built in Loop 020
- **Context:** the owner's directive of 2026-12-17: « permettre depuis l'interface Web locale du Hub de lancer un workflow de SAUVEGARDE firmware, avec état, précontrôles, confirmation explicite, journal, gestion des erreurs et fichiers de sortie protégés. Développe d'abord le branchement UI→backend en mode simulation/mocks … sans ouvrir COM ni effectuer de lecture matérielle réelle avant autorisation séparée ».
- **Choice (proposed):** `hub/pocket_hub/backup_flow.py`.
  - **Prechecks:** seven, in a fixed order: reader, free port, X4 Pro hardware, esptool, a private writable folder, room for two reads, no other job.
  - **Plan and phrase:** the same rules as everywhere (`operations.py`).
  - **The job:** one at a time, in a thread. It has four stages the page follows: flash id, first read, second read, checks.
  - **The executor:** `EsptoolExecutor`, the same as the terminal command's. Its runner is `SimulatedEsptool`, product code that starts no program and opens no port. It answers like esptool 5.3.0 from a made-up 16 MB flash, and can fail in four named ways so that the page's error handling can be seen.
  - **Protected files:**
    - simulated files go to `<data>/simulated/backups`, never `<data>/backups`, where real ones go;
    - folders are private (0700 where modes exist);
    - names come from the clock, and nothing is overwritten;
    - kept files and records are read-only (on Windows, the read-only attribute);
    - an unfinished read leaves no file;
    - the page gets records (name, size, SHA-256, checks), never bytes or paths, and no message carries a path.
  - **The journal is shared** with the page's plans, now behind a lock.
- **Alternatives:**
  - A fake in the browser only: it would test nothing of the backend.
  - A dry run with made-up results: it would not exercise the executor, the checks or the files.
  - The real reader from the page: it needs the owner's separate go.
- **Consequences:**
  - Going real from the page later means swapping two parts: the device source (a listed real port) and the runner (`SubprocessRunner`). A safety test now forbids the page's code from naming the real runner, so that swap must be a visible, reviewed change.

## D-068 · RC6 is not offered until it is a firmware; the page's installs are simulated and always name a kept backup — proposed (2026-12-18); built in Loop 021
- **Context:** the owner's authorisation of 2026-12-18: « prépare RC6 dans Pocket Hub … (1) auditer les artefacts/builds RC6 réels disponibles, vérifier si RC6 est seulement un portail simulateur ou un firmware ESP32 flashable; ne jamais présenter un simulateur comme firmware installable; (2) préparer pipeline reproductible de build et manifest compatible X4 Pro … (3) intégrer dans l'UI Hub existante la sélection RC6, validation des artefacts et précontrôles, assistant de mise à jour en simulation, avec sauvegarde préalable obligatoire dans le plan ». The audit (`docs/rc6-readiness.md`) found that RC6 is today the web portal: a host-tested core and a page served by the simulator, in no firmware build. No GitHub Release exists.
- **Choice (proposed):**
  - **RC6 is not offered.** The Hub keeps offering only releases it verified itself (manifest, SHA-256, image header, eight X4 Pro checks). The Firmware page shows a card « RC6, the web portal · Not a firmware yet », with the reason.
  - **Made-up releases have made-up names.** In tests and pictures they are called `made-up-rc` (version `0.0.1-test`), never `rc6`.
  - **The manifest gains an optional `provenance` block,** written by `release.sh` from `build-info.json`: the FreeInk SDK commit, `SOURCE_DATE_EPOCH`, the PlatformIO version, and `built_by` (`release.sh` or `release-draft`). Strict when present; older manifests still read.
  - **The partition layout is read from the owner's own backup,** not from the manifest (the reader keeps its own table, D-016).
  - **The page's update assistant becomes a full simulated install.** `backup_flow.py` gains `prepare_update`: twelve prechecks, among them:
    - a backup this Hub took, kept read-only, less than 24 h old;
    - passing `check_backup` with the new image's size.

    Then a `flash_app` plan naming that backup, its phrase, and a job of four stages (check again, flash id, write, verify). It runs through `EsptoolExecutor` with `SimulatedEsptool`, whose `write-flash` writes nothing anywhere.
  - **One job at a time** across backups and installs.
  - **The typed backup digest and « Use a made-up backup » are removed** from the assistant: a plan can no longer name a backup the Hub did not keep.
- **Alternatives:**
  - Building an « RC6 » from the current tree: it would be RC5's bytes under another name.
  - Listing RC6 as « coming » in the release list: it would sit next to installable releases and could be mistaken for one.
  - Keeping the typed digest: it lets a plan name a backup nobody checked.
- **Consequences:**
  - The way to a real install is now only:
    - the portal integrated into the firmware (portal stream);
    - a release folder;
    - the owner's merge and publication (D-066);
    - then, on the owner's go for each phase, the swap of the device source and the runner (D-067's consequence) and the real phases of D-063.
  - The rehearsal planner below the assistant is unchanged and still accepts typed digests, for dry runs only.

## D-069 · The Hub takes RC6 from CI as any release; the manifest refuses unknown fields; a rollback is rehearsed in simulation only — proposed (2026-12-18); built in Loop 023
- **Context:** the owner's directive of 2026-12-18: « intégrer les artefacts RC6 de la Loop 022 (PR #18 …) dans Pocket Hub et valider le parcours complet en simulation Windows/WSL … vérifie sauvegarde préalable, refus d'artefacts invalides, simulation de mise à jour et rollback … Ne traite pas les décisions D-051 à D-056 comme approuvées ». Loop 022 made RC6 a firmware (0.7.0) and a release folder; CI run 50347416652 built it twice to `928d8908…70ac07`.
- **Choice (proposed):**
  - **No special case for RC6.** The Hub takes the CI artifact's folder through the same `verify-release` and `import-release` as any release, and offers it only once imported. The Firmware card now says « RC6, the web portal in the firmware · Built, never run on a reader » and that D-051 to D-056 wait for the owner.
  - **A manifest field the Hub does not know is refused,** at every level (top, `image`, `hardware`, `install`, each `files` entry). Found by tampering with a copy of the real RC6 folder: `"flash_bootloader": true` was silently ignored and the folder imported. A field the Hub ignores could one day be read by another tool as a request.
  - **The rollback is rehearsed, not built.** After an install job, finished or failed, the assistant offers « Rehearse the rollback to this backup »: seven checks (reader, X4 Pro, backup kept read-only, backup passes its checks, less than 24 h old, esptool, no job), a `restore` plan writing the whole backup from `0x0`, its phrase `restore <device> <4 hex>`, four stages. The commands are those of `docs/flash-procedure.md` §4b, run against `SimulatedEsptool` only, by `BackupFlow._run_rollback`, which is never given a real runner. **The real executor still refuses a restore** (`restore_not_built`): a real rollback stays the manual §4b procedure, under its own authorisation.
- **Alternatives:**
  - Building restore into `EsptoolExecutor`: it would add the first real 16 MB write path of the Hub. That is the owner's decision, not a side effect of a simulation loop.
  - Rolling back by installing RC5's app image: `upgrade_from` would refuse rc6 → rc5, and the backup restores the settings too (D-016's rollback is the full backup).
  - Ignoring unknown manifest fields for forward compatibility: the format is versioned (`pocket-brain-firmware/1`); a new field means a new format.
- **Consequences:** the whole path (backup, install rc5 → rc6, rollback) runs on Windows and WSL with the real RC6 folder, in simulation. A real rollback needs the owner's decision on building restore into the Hub, or the manual procedure.

## D-070 · « My device »: the page identifies and backs up the real reader on the owner's click — the direction is the owner's (2026-12-18); the details are proposed; built in Loop 024, **never run on the reader**

- **Context:**
  - Until Loop 023a the page never reached a device: only the terminal command `hardware` did, one phase per typed phrase (D-063 to D-065).
  - The owner's directive of 2026-12-18: « implémente UX 'Mon appareil' : sélection explicite COM7/autres ports, identification réelle déclenchée uniquement par clic utilisateur … parcours sauvegarde physique complet avec double lecture, SHA256, stockage sécurisé, confirmations, journal et états d'erreur … Distingue sans ambiguïté Simulation vs Réel … l'utilisateur veut une interface sans terminal. »
- **What is the owner's:** a real identify and a real backup from the page, each started by the owner's click; an explicit port choice; Simulation and Real told apart without ambiguity; no terminal needed to use them.
- **What is proposed (Loop 024), and waits for the owner:**
  - **One module, `hub/pocket_hub/mydevice.py`.** It plans with the same rules and phrase (`operations.py`) and runs the same executor and esptool commands (`esptool_exec.py`) as the terminal command. It never builds the runner that starts esptool: `cli.py` hands it one.
  - **The port is the owner's choice.** It comes from Windows's read-only list. None is chosen by default, even when one port is the only « possibly your X4 Pro ». Any listed port can be chosen; actions are offered only on one listed as `303A:1001`. The list is read again at each check and again just before the job runs.
  - **Every action, every time:** the checks; a plan with its steps; a warning that starts with « REAL »; the phrase `identify usb-com7 xxxx` or `backup usb-com7 xxxx`, typed; then Start. One plan runs once and expires after 5 minutes.
  - **A backup needs an identify** of the same port in the last 15 minutes, so the owner has seen the flash id first.
  - **The backup** is the terminal's: `flash-id`, `read-flash 0x0 16MB` twice into two new files, the two SHA-256 compared, `dump.check_backup`, one file kept read-only with its record in `<data>/backups` (private folder), never overwritten. An unfinished read keeps no file. Two reads that differ are both kept, read-only, for a look.
  - **One real job at a time.** The port cannot be changed while one runs.
  - **The journal** of real actions is hash-chained and shown in the panel. It is also added to `<data>/journal.jsonl`, the file the terminal command writes. Neither keeps esptool's output, which carries the chip's MAC address.
  - **Simulation and Real:** the panel carries a solid « Real · your reader » tag and a thick frame. While a real job runs, the strip turns to ink and says « REAL — a real action is running on your reader on COM7 ». The rest of the page keeps saying Simulation. The status reports `hardware_actions: on_request`.
  - **On by default** on Windows with the port list; `serve --no-hardware` turns it off. Off Windows, or with `--no-usb`, the panel says why it is off.
  - **Not built:** restore and `flash_app` are named in the module and refused with `not_built` (« Loop 025 »). Erase and eFuse do not exist anywhere in the Hub.
- **Why:** the owner wants no terminal. One path to the reader, the terminal's, keeps one set of checks and one set of tests. Asking for an identify before a backup costs one click, and shows that the port answers before a read of several minutes.
- **Alternatives:**
  - A second executor for the page: two paths to keep equal.
  - Choosing COM7 automatically when it is the only candidate: refused by the directive (« sélection explicite »).
  - Off by default, turned on with `serve --hardware`: safer, but it needs the terminal the owner wants to avoid. It is still available the other way round, with `--no-hardware`.
- **Costs:**
  - **The page can now read the whole reader.** It writes nothing to it, but a backup holds the Wi-Fi settings and secrets in NVS; it stays on this computer, read-only, never sent to the page.
  - A started backup cannot be cancelled from the page: stopping it means unplugging, which keeps no file.
  - Launching the Hub still needs one command (D-071).
- **Evidence (a computer only):** `tests/test_mydevice.py` (25 tests with a made-up port list and the simulated esptool as runner), `tests/test_safety.py` (`test_the_page_reaches_the_real_reader_only_through_my_device`), three browser tests, `tests/web/core.test.mjs`. **Not shown:** any of it against the real reader.
- **Who decides:** the owner.

## D-071 · Opening Pocket Hub without a terminal — proposed (2026-12-18), not built

- **Context:** the owner wants an interface without a terminal (Loop 024). The Hub is still started with `python -m pocket_hub serve`, and its address, with this run's key, is printed in that terminal.
- **Choice (proposed for Loop 025):** a launcher on Windows (a shortcut that starts the Hub in the background) that opens the page in the default browser by itself. That needs one module allowed to open the browser (`webbrowser` or `os.startfile`), both forbidden today by `tests/test_safety.py`.
- **Alternatives:** a packaged app (PyInstaller): heavier, and a new build to verify; a Windows service: runs when nobody asked.
- **Who decides:** the owner.

## D-066 · A `release-draft` workflow makes draft pre-releases; the owner publishes by hand — decided by the owner (2026-12-17); built in Loop 019, never run
- **Choice:** `.github/workflows/release-draft.yml`.
  - **How it starts.** By hand only (`workflow_dispatch`), from `main` only.
  - **What it checks first.** The inputs' form (tag `rcN`, `upgrade_from`), and that no release or tag with that name exists.
  - **What it builds.** It runs `release.sh` (manifest and Hub check included), then checks a reproducible second build.
  - **What it creates.** `gh release create --draft --prerelease` with the six files and their digests in the notes. Its only write permission is `contents: write`, on that job.
- **Consequences:**
  - It can be started only once it is on `main`, so nothing runs before the stack is merged.
  - Publishing stays the owner's click. The Hub sees a release only once it is published (D-061).

## D-090 · Pocket Hub's own process is the MCP client of the reader, over HTTPS with the reader's key pinned — proposed (2026-12-18)

- **Context:** the owner asked for a concrete contract for the Hub's « MCP » section (Loop 026). The reader refuses any request that carries a browser `Origin`, and a page cannot pin a certificate.
- **Choice:** the Hub's Python process talks to the reader; its page never does. The pin (SHA-256 of the reader's public key) is compared after the handshake and before any byte is sent.
- **Alternatives:** the page calling the reader (refused by the reader, and no pin); plain HTTP on the home network (the reader does not serve it).
- **Evidence (a computer only):** `contracts/reader-mcp/1/`, fixture 01 (`forbidden_origin`), the probe's wrong-pin check in `make e2e` (exit 3, no request in the server's log). The Hub stream reports its client already works this way (Loop 025).
- **Who decides:** the owner.

## D-091 · The reader is found by an address the owner gives and recognised by its pin — proposed (2026-12-18)

- **Choice:** the owner types the address the reader shows, or pastes its pairing text, which carries the pin. mDNS (`pocketbrain.local`) is a help to find an address, never a proof of who answers. A changed pin means a new pairing, checked on the reader's screen.
- **Why:** the network proves nothing; the screen in the owner's hand does.
- **Evidence:** [docs/reader-mcp.md](docs/reader-mcp.md) §4. mDNS was not observed in this loop.
- **Who decides:** the owner.

## D-092 · Read-only first — the direction is the owner's (2026-12-18: « Prévoir read-only initial, écritures seulement sur approbation »); the details are proposed

- **Choice (proposed details):** the Hub pairs with `read`, and with `habits` only when the owner ticks it. It calls a tool only if its name is on the contract's list of six read-only tools **and** the reader marks it `readOnlyHint: true`. Any write (the habit list with `pb_habit_setup`, later a profile) needs the owner's separate approval of that write.
- **Evidence (a computer only):** the probe, left to itself, calls no tool outside the list (a test); the reader refuses a write to a token without `write` (fixtures 03, 05; `test_profile`).
- **Not approved:** any write from the Hub to the reader.
- **Who decides:** the owner.

## D-093 · A Pocket Habit profile is one strict JSON file, `pocket-habit-profile/1`, identified by the SHA-256 of its bytes — proposed (2026-12-18); prototyped on a computer

- **Choice:** at most 8,192 bytes and 8 levels; an unknown field is refused; the text is read strictly (no key twice, no key with an escape, nothing after the document, whole numbers written whole) so that one digest can never name two profiles. A free object `x` belongs to the tool that made the file. The shape is Loop 028's, field for field.
- **Alternatives:** front matter in a Markdown note, as the habit list is today (no nesting, and goals need it); a lenient reading with unknown fields ignored (a typo in a field name would silently drop a goal).
- **Evidence (a computer only):** `contracts/pocket-habit-profile/1/` (schema, 9 valid and 76 refused examples with verdicts written by hand first), `lib/pb_profile`, `make test`.
- **Who decides:** the owner.

## D-094 · Profiles live on the card as write-once files named by the minute they were installed; the newest valid one is in use — proposed (2026-12-18); prototyped on a computer

- **Choice:** `Areas/Habits/profiles/profile-YYYY-MM-DD-hhmm.json` (a second in the same minute ends in `-2`). The newest file not dated after today that the judge accepts is in use; the date in its name is the profile's first day in use; a refused file is passed over and named with its code. Nothing is edited or deleted, and no count is stored.
- **Changed during the loop:** the mission's draft numbered the files (`profile-rNNNNNN.json`). A dated name is what the reader already does for its habit list, needs no counter, and gives the first day in use that Loop 028's rule C9 needs. The UX and presets sessions were told.
- **Consequences:** it trusts the reader's clock, as every note does; RC5 and RC6 never open that folder.
- **Evidence (a computer only):** `select_profile`, `test_selection` (each refused example placed as the newest file: the earlier profile stays in use), `pbprofile today`.
- **Who decides:** the owner.

## D-095 · The reader is the judge of a profile; the Hub reaches the same verdicts on shared examples — proposed (2026-12-18)

- **Choice:** one set of examples with expected codes (`expected.json`) and scenarios with expected numbers. A builder that validates with the JSON Schema alone is wrong: 28 of the 76 refused examples pass the schema.
- **Evidence (a computer only):** two independent judges agree on all 85 examples (the C++ judge; `tools/pbprofile/check_schema.py` for what a schema can say); 136 deliberate faults in the judge and the engine, and 12 in the choice of the profile in use, see the report of Loop 026.
- **Who decides:** the owner.

## D-096 · Sync between Pocket Hub and the reader comes in stages; nothing past stage 0 is built — proposed (2026-12-18)

- **Choice:** stage 0, today: nothing is installed; the Hub may compute a profile's counts itself from `pb_habit_summary` (read-only), and may send the habit list with `pb_habit_setup` only if the owner approves that write. Stage 1, a later firmware: two read-only tools (the profile in use with today's counts; a check of a candidate). Stage 2: an install that answers `pending` and is completed by a « yes » pressed on the reader, naming the digest of the profile it replaces.
- **Why stages:** each one is useful alone, and the first needs no firmware and no write.
- **Evidence (a computer only):** stage 0's computation from the real `pb_habit_summary` tool run in memory (`test_profile`). Never run against a reader. Stages 1 and 2 are a design: [docs/pocket-habit-engine.md](docs/pocket-habit-engine.md) §6 and §7.
- **Who decides:** the owner, stage by stage.

## D-097 · The prototype stays outside the firmware; the RC6 image does not change in Loop 026 — assumed (2026-12-18)

- **Choice:** `lib/pb_profile` is a host library. `firmware/build.sh` copies a named list of libraries and this one is not on it.
- **Why:** the Hub stream had just integrated image `c1943c59…b9d5b2`; a third image under the tag `rc6` would undo that work.
- **Evidence:** see the report of Loop 026 for the firmware build of this branch and its digest.
