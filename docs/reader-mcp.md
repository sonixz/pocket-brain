# The reader's MCP server: audit and contract for Pocket Hub

> Loop 026 · Last reviewed: 2026-12-18
> What the MCP server on the X4 Pro really is in RC5 (on the owner's reader) and in RC6 (built, never run on a reader), what is only planned, and what Pocket Hub can rely on to find the reader, connect to it and read from it.
> The machine-readable form is [contracts/reader-mcp/1/](../contracts/reader-mcp/1/README.md): the facts in `contract.json`, six scripted exchanges, and a probe that replays them in `make e2e`.
> **Nothing in this loop touched a reader.** No request was sent to one, no port was opened, nothing was written.

Related: the portal for a browser is [web-portal-api.md](web-portal-api.md) · TLS and secrets: [security-tls-secrets.md](security-tls-secrets.md) · RC6 as built: [rc6-firmware.md](rc6-firmware.md) · the Hub and the reader's hardware: [hub-hardware.md](hub-hardware.md).

## How to read the status of a fact

| Status | Meaning |
|---|---|
| **Measured on a reader** | Seen on the owner's X4 Pro, with the firmware version and the date. |
| **Established on a computer** | The reader's own code, run in the simulator or in the host tests of this repository. |
| **Read in the code** | Firmware wiring that no computer test runs (the ESP-IDF web server, Wi-Fi, mDNS, NVS). Compiled, never executed here. |
| **Never run** | Built, and never executed on a reader. Everything that is new in RC6 is in this state. |
| **Planned** | Not built. |

## 1. The answer in one page

1. **The server is real and it is on the owner's reader.** RC5 (firmware 0.6.0) serves MCP over HTTPS on port 8765; the owner paired agents with it and read notes and habit history through it on 2026-12-17 (**measured on a reader**).
2. **There is no HTTP.** The mandate says « transport HTTP LAN Wi-Fi »: the reader has no plain HTTP listener at all, on any port. It is HTTPS with a self-signed certificate, and the client trusts it by a **pin** it checks itself, not by a certificate authority.
3. **A web page cannot be the client.** The reader refuses every request that carries an `Origin` header, which a browser adds to every request a page makes. Pocket Hub's own Python process must be the MCP client; its page asks that process.
4. **One connection at a time.** The reader's memory allows one TLS session. A second connection pushes the first one out. One request, one connection, one after the other.
5. **The server is up only while the owner keeps the Pocket Brain screen open on the reader.** Closing it stops the server and leaves Wi-Fi. RC6 also stops it after 15 quiet minutes unless the owner chose otherwise. « The reader does not answer » is the normal state, not an error.
6. **Nine tools exist; six only read.** The owner grants permissions on the reader's screen at pairing: `read`, `habits` (health data), `write`. A token without `write` cannot write whatever the client sends: the reader refuses, and that is tested.
7. **The first Hub version is read-only**: it asks for `read` (and `habits` when the owner ticks it), never for `write`, and calls only the six reading tools. Writes need the owner's separate approval (D-092).
8. **RC6 changes almost nothing in MCP**: the version text, the idle stop and a sentence about it in `instructions`. The nine tools, their descriptions and their schemas are the same source files as RC5's (compared in section 2).
9. **Not there yet**: no status tool (battery, memory, time before the stop), no Pocket Habit profile tool, no token rotation. Section 11.

## 2. Real and planned

| Subject | RC5, 0.6.0 (on the reader) | RC6, 0.7.0 (built) | Status and source |
|---|---|---|---|
| MCP over HTTPS on port 8765 | yes | yes | **Measured on a reader** (RC1 on 2026-12-16, again with RC5 on 2026-12-17, the owner's sessions with a coding agent); `PocketBrainService.cpp` |
| Plain HTTP | none | none | **Read in the code**: one `httpd_ssl` server, `transport_mode` secure |
| Certificate: self-signed EC P-256, made on the reader, kept in its NVS | yes | same | **Measured on a reader**: the pin on the screen equals the pin of the key served, and it did not change when RC5 replaced RC4 (2026-12-17). Generation: **established on a computer** (`test_tls`) |
| Pairing with a code shown on the screen, approval on the reader | yes | same | **Measured on a reader** with `tools/pb-pair.sh` (2026-12-16, 2026-12-17) |
| Tokens kept across restarts and firmware updates | yes | same | **Measured on a reader**: agents paired under RC4 still worked under RC5 (2026-12-17) |
| The nine tools | yes | same sources | **Established on a computer**: `git diff origin/main` over the MCP and tool sources shows the version text, a setter for `instructions` and nothing else. On the reader: a token with read and habits was offered 8 tools, a token with read 4, one with read and write 5 (2026-12-17) |
| `initialize`, `tools/list`, `tools/call` with protocol 2025-11-25 | yes | same | **Measured on a reader**: `initialize` and `tools/list` in 0.4 s (2026-12-16) |
| Protocol 2026-07-28 (`server/discover`, per-request headers) | in the code | same | **Established on a computer** (`test_mcp`, fixture 05). **Never run** on a reader: no client used it there |
| mDNS name `pocketbrain.local`, service `_pocketbrain._tcp` | yes | adds TXT `portal` | **Read in the code**. Whether the owner's computers resolve it was not measured; the pairing done on 2026-12-16 used the IP address the QR text carries |
| Discovery document `GET /.well-known/pocket-brain` | yes | same | **Established on a computer** (fixture 01) |
| Request refused when it carries an `Origin` | yes | same | **Established on a computer** (fixture 01): the firmware gives an empty allow-list |
| Back-off after failed authentications | yes | same | **Established on a computer** (fixture 06, `test_mcp`) |
| Request headers, all together | 1,024 bytes | 2,048 bytes | **Read in the code** ([rc6-firmware.md](rc6-firmware.md), section 5) |
| Server stops by itself when idle | no | after 15 min by default; the owner can choose 30, 60, 120 or never | **Established on a computer** for the rule; **never run** on a reader (D-054) |
| `instructions` tells when the server stops | a fixed sentence | the rule of the moment | **Established on a computer** ([rc6-firmware.md](rc6-firmware.md), section 3) |
| Web portal on the same port, under `/portal` | no | yes | **Never run** on a reader |
| A tool that tells the reader's state | no | no | **Planned**, section 11 |
| A tool for Pocket Habit profiles | no | no | **Planned**: [pocket-habit-engine.md](pocket-habit-engine.md) |

## 3. Transport and trust

| Fact | Value | Status |
|---|---|---|
| Scheme and port | `https`, 8765 | Measured on a reader |
| TLS | 1.2 on the reader (ESP-IDF `esp_https_server`, mbedTLS). The simulator also accepts 1.3 | Read in the code |
| Certificate | self-signed, EC P-256, subject and DNS name `pocketbrain.local`, valid 2026-01-01 to 2045-12-31 | Established on a computer |
| What the client trusts | the **pin**: base64 of the SHA-256 of the certificate's SubjectPublicKeyInfo. It is what `curl --pinnedpubkey sha256//<pin>` takes | Measured on a reader (`tools/pb-pair.sh` uses curl this way) |
| Where the owner reads the pin | on the reader's pairing screen, and inside the pairing QR text | Measured on a reader |
| Name check | none is possible: the client reaches the reader by IP address and the certificate names `pocketbrain.local`. The pin replaces it | By construction |
| Connections at once | 1 (`max_open_sockets = 1`, the oldest is closed for a new one) | Read in the code |
| Server-sent events, long polling | none: `GET /mcp` answers 405 | Established on a computer |

**The client's rule**: open the connection, finish the handshake without asking the TLS library to verify anything, read the certificate the server presented, compute its pin, compare it with the stored pin, and only then send the request. If the pin differs, send nothing, close, and tell the person. `test/e2e/reader_mcp_contract.py` does exactly this with Python's standard library (`spki_pin` walks the certificate's DER to the public key, since the `ssl` module gives no helper for it; `https_request` compares before it writes). `make e2e` checks that a wrong pin leaves no request in the server's log.

A pin that changes means the reader made a new identity (its storage was erased) and has forgotten every token. The client must not accept the new pin by itself: the owner checks it on the reader's screen and pairs again.

**Why a page cannot call the reader.** Any request with an `Origin` header gets `403 forbidden_origin`, before authentication. Browsers add that header to every cross-origin request and to every `POST`. This is the reader's protection against a web page the owner happens to visit while the server is up; it also means Pocket Hub's page must go through the Hub's process (D-090).

## 4. Finding the reader and connecting

```mermaid
sequenceDiagram
    autonumber
    actor Owner
    participant Page as Pocket Hub page
    participant Hub as Pocket Hub process
    participant Reader as Reader, port 8765
    Owner->>Reader: opens Pocket Brain, then Pair agent
    Reader-->>Owner: shows address, pin and an 8-character code
    Owner->>Page: types the address and the code, or pastes the pairing text
    Page->>Hub: connect to this address
    Hub->>Reader: TLS handshake
    Reader-->>Hub: certificate
    Hub->>Hub: computes the pin of the key presented
    Hub-->>Page: this pin, compare it with the reader's screen
    Owner->>Page: confirms the pin
    Hub->>Reader: POST /pair with code, name and permission read
    Reader-->>Hub: 202 pending
    Reader-->>Owner: asks, with the name and the permissions
    Owner->>Reader: approves
    Hub->>Reader: GET /pair/id
    Reader-->>Hub: token, once
    Hub->>Hub: stores token and pin privately
    Hub->>Reader: POST /mcp tools/list
    Reader-->>Hub: the tools this token may call
    Hub-->>Page: connected, reading only
```

The owner does three things on the reader (open the screen, choose « Pair agent », approve) and gives the Hub the address, the code and, by comparing, the pin. Each request in the diagram is its own connection. Steps 8 and 9 are skipped when the owner pastes the pairing text: it carries the pin, and the Hub compares by itself. The Hub computes the pin at every connection, not only the first.

**Three ways to learn the address**, from the most to the least dependable:

1. **The pairing text.** The reader's QR code holds `pocketbrain://pair?host=pocketbrain.local&port=8765&code=…&pin=…&ip=…`. Pasted into the Hub it gives the address (`ip`), the pin and the code in one go. The pin there is URL-safe base64 without padding. This is the route `tools/pb-pair.sh` takes, and the one **measured on a reader**.
2. **Typed.** The reader's Ready screen shows « IP … ». The port is always 8765.
3. **mDNS.** `pocketbrain.local`, service `_pocketbrain._tcp` with TXT records `path=/mcp`, `pair=/pair`, `proto=https` (and `portal=/portal` from RC6). Python's standard library has no mDNS browser; `socket.getaddrinfo("pocketbrain.local", 8765)` works where the operating system resolves `.local`, which Windows and some networks do not do reliably. **Not measured** on the owner's network. Use it to offer « Found at … », never to prove anything.

`GET /.well-known/pocket-brain` needs no token and tells: `name`, `mcp_endpoint`, `pair_endpoint`, `mcp_protocol_versions`, `scheme`, `tls_pin` and `pairing_open`. It is useful to confirm « this is a Pocket Brain reader and it shows a code now ». It proves nothing about which reader answers: only the pin compared with the reader's own screen does.

The pairing answer contains `mcp_url`, which names `pocketbrain.local`. Keep the address the owner gave; the name may not resolve on the computer.

The reader's address is given by the network's router and can change from one day to the next. A client that stored an address and gets no answer should try `pocketbrain.local`, then ask for the address again; the stored pin tells whether the reader found is the same one.

## 5. Pairing, tokens and permissions

| Fact | Value | Status |
|---|---|---|
| Code | 8 characters among A–Z and 2–7, shown 120 s, one use, 5 wrong tries then the pairing closes | Established on a computer (`test_mcp`); the flow measured on a reader |
| Request | `POST /pair` with `code`, `client_name` (1 to 48 printable ASCII characters, shown to the owner), `scopes` (a list among `read`, `write`, `habits`; `read` when absent) | Established on a computer (fixture 02) |
| Answer | `202` with `request_id` and `poll`; then `GET /pair/<id>`: `pending`, then once `approved` with `token`, `token_id`, `scopes`, `mcp_url`; `403` denied; `410` expired; `404` afterwards | Established on a computer (fixture 02) |
| The owner's choice | approve or refuse, as asked. The reader's screen says what is asked, and warns for `habits` | Measured on a reader (2026-12-17) |
| Token | `pbt_` and 43 characters (256 random bits). The reader keeps only its SHA-256 | Established on a computer |
| Picking the token up | within 60 s of the approval, in one answer; a token not picked up is revoked | Established on a computer |
| Waiting for the owner | poll `GET /pair/<id>` every 2 to 3 s, one connection at a time; a poll never counts as a failed attempt. Sending the code does not extend the 120 s: give up about 125 s after the owner opened pairing, and at once on 403, 404 or 410 | Read in the code (`lib/pb_mcp/src/pairing.cpp`) |
| Agents at once | 16 | Established on a computer |
| Revocation | by the owner on the reader: the Pocket Brain screen lists the paired agents by name and token id, and a second press on one removes it; the token then gets `401`. **No request lets a client revoke its own token** | Established on a computer (fixture 02); the list of agents seen on the reader |
| Rotation, expiry | none. A token lives until it is revoked or the reader's storage is erased | By construction |
| Permissions after pairing | fixed. To get another permission, pair again | By construction |

| Permission | Lets a token | Asked by the first Hub |
|---|---|---|
| `read` | list, search and read the notebook, **except** everything under `Areas/Habits/` | yes |
| `habits` | call the habit tools that read; with `read`, see the notes under `Areas/Habits/` | only when the owner ticks it, with the words « health data » |
| `write` | create a note in `Inbox/`; with `habits`, add a habit log and replace the list of habits | **no** |

Nothing tells a token its own permissions after pairing: the client keeps the `scopes` text of the pairing answer next to the token. What `tools/list` offers is a hint, with one known defect (section 9).

**Back-off.** A `POST /mcp` without a valid token, and a wrong pairing code, each count as a failure for the client's address. Five are free. From the sixth, that address gets `429` with `Retry-After`: 1 s, doubling at each further failure, at most 5 minutes; **a valid token from the same address gets 429 too** while the wait lasts. A quiet quarter of an hour clears it. So a client that receives `401` stops and tells the person; it never retries in a loop, because the loop would lock out the Hub's other calls and a new pairing.

## 6. The protocol

- JSON-RPC 2.0, one JSON object per `POST /mcp`, one JSON object back. No batch, no stream, no session id: every call stands alone, and nothing has to be kept alive.
- Headers: `Content-Type: application/json`, `Authorization: Bearer <token>`, and `Accept` including `application/json` when the client sends one.
- Use protocol revision **2025-11-25**: it is the one measured on a reader. `initialize` returns the server's name and version and the `instructions`; `notifications/initialized` gets `202` with no body. Neither is required before `tools/list` or `tools/call`, since the server keeps no session. The 2026-07-28 revision is served too (fixture 05) and was never tried on a reader.
- **Two kinds of failure.** A problem in a tool comes back as `HTTP 200` with `result.isError: true` and a sentence in `result.content[0].text`. A protocol problem comes back as a JSON-RPC `error`: `-32700` not JSON, `-32600` not a request or a batch, `-32601` unknown method, `-32602` unknown tool or bad arguments.
- Successful reading tools give the same data twice: a text for a person in `content[0].text` and an object in `structuredContent`. `pb_read_note` gives the note's text only.

### The nine tools

| Tool | Reads only | Needs | What it gives |
|---|---|---|---|
| `pb_list_places` | yes | read | the five PARA folders |
| `pb_list_notes` | yes | read | paths and sizes, all or one of the five folders; at most 4,000 |
| `pb_read_note` | yes | read (and habits for a path under `Areas/Habits/`) | the text of one note, at most 262,144 bytes |
| `pb_memory_search` | yes | read | at most 20 notes by words, with a score and an excerpt |
| `pb_habit_checkins` | yes | habits | the latest check-ins, at most 200 |
| `pb_habit_summary` | yes | habits | day by day over 1 to 90 days, with averages and the list of habits |
| `pb_capture_note` | **no** | write | creates a note in `Inbox/` |
| `pb_habit_log` | **no** | habits and write | adds a dated habit note |
| `pb_habit_setup` | **no** | habits and write | replaces the list of habits |

Titles, descriptions and input schemas are in `contract.json`, taken from the server's own answer, and fixture 05 fails when one of them changes. No tool deletes or changes an existing note: the three writing tools only add files.

## 7. Limits of the reader

| Limit | Value | Status |
|---|---|---|
| Internal RAM free with the server up | 88 KB, largest block 47 KB | Measured on a reader (RC2.1, 2026-12-16; [pre-flash-readiness.md](pre-flash-readiness.md), section 13). Not measured again for RC5 |
| RAM for one TLS handshake | about 45 KB, then about 32 KB while the connection is open | Measured on a reader (same document, section 12) |
| Time for one call with its own handshake | 0.41 to 0.49 s on the owner's network | Measured on a reader (RC2.1) |
| Connections at once | 1 | Read in the code |
| Request body | 65,536 bytes, then `413` | Established on a computer (fixture 01) |
| Request headers, all together | 1,024 bytes in RC5, 2,048 in RC6, then `431` from the web server itself | Read in the code |
| A body that stops arriving | dropped after three silent waits of 5 s (RC6) | Read in the code |
| The server's task stack | 10 KB | Read in the code |
| A note read | 262,144 bytes | Established on a computer |
| Answers | built whole in memory before they are sent: a list of 4,000 notes or 90 days of history is the upper end. Their size on the reader is **unknown** | Hypothesis |

What follows for a client: one call at a time, never in parallel; a timeout of about 10 s for a call; no polling faster than the person needs (each call is a full handshake that takes most of the reader's free memory while it lasts); ask for small pages first (`limit`, `days`) and more only when the person asks.

Whether the reader keeps a connection open for several requests (keep-alive) was not measured; the simulator answers one request per connection. A client built on one request per connection is right in both cases.

## 8. When the service is there

```mermaid
stateDiagram-v2
    [*] --> Down
    Down --> Up: the owner opens Pocket Brain and Wi-Fi joins
    Up --> Down: the owner leaves the screen
    Up --> Down: RC6, quiet for the chosen time
    Up --> Down: Wi-Fi lost, or the reader is switched off
    Up --> Up: a call with a valid token, the quiet time starts again
```

The server exists only between the moment the owner opens Home > File Transfer > Pocket Brain and the moment that screen closes. While it is up the reader does not go to sleep. Tokens and the certificate stay in the reader's own storage, so after a stop the same token works again as soon as the screen is open.

| What the client sees | What it means | What to say |
|---|---|---|
| No connection within the timeout, or refused | the screen is closed, the reader sleeps or is elsewhere, or its address changed | « The reader does not answer. Open Pocket Brain on the reader. » Never « broken », never anything about the token |
| The key presented does not match the pin | another device has this address, or the reader was reset | « This is not the reader you paired with. Nothing was sent. » Stop |
| `401` with a stored token | the owner removed this agent on the reader, or the reader was reset | « The reader no longer accepts this computer. Pair again on the reader. » Stop, no retry |
| `429` | too many failures from this computer | « Wait N seconds », once, with `Retry-After` |
| A call answered | connected | version, permissions kept from pairing, tools |

**RC6's idle stop.** After the chosen time (15 minutes unless the owner changed it; 30, 60, 120 or never) without a call answered for a valid token, a signed-in browser request or a key pressed on the reader, the server stops as if the owner had left the screen. A client that polls keeps the server up and the reader awake, which costs battery: the Hub should call when the person looks at the section or presses « Refresh », not on a timer. The last sentences of `instructions` state the rule of the moment in English prose; there is no field for it, and no way to know how much time is left. **Never run** on a reader.

A client cannot learn the reader's battery, free memory or clock state through MCP today.

## 9. Known defects a client must live with

| Defect | Seen | What the client does |
|---|---|---|
| `tools/list` offers `pb_habit_log` and `pb_habit_setup` to a token with `habits` and without `write`. Both refuse the call | on the reader, RC5, 2026-12-17; fixture 04 | decide what is callable from `read_only_tools` and from `readOnlyHint`, not from what is offered |
| A call refused for lack of `habits` says « this token is read-only … allow write access » | on the reader, RC5, 2026-12-17; fixture 03 | trust `isError`; do not show that sentence as the reason |
| `pb_list_notes` takes only the five folder names; « Areas/Habits » gives « No notes » | on the reader, RC5, 2026-12-17 | list `Areas` and filter by prefix |
| `pb_habit_checkins` answers `truncated: true` as soon as `Areas/Habits/` holds a note that is not a check-in (the list of habits, a day note, a log), even when every check-in was returned: it compares the check-ins shown with every habit note | on the simulator, 2026-12-18 (this loop), and read in `lib/pb_memory/src/memory_tools.cpp`, the same file as RC5's; not looked for on a reader | do not offer « more » from that field |

They are recorded in [BACKLOG.md](../BACKLOG.md). Fixing them changes the firmware, which this loop does not touch; the contract describes the server as it is.

## 10. What Pocket Hub's first version does

The owner's rule (2026-12-18): read-only first, writes only on approval.

| Rule | How it is held |
|---|---|
| Ask for `read`; `habits` only on the owner's tick; never `write` | `hub_first_version` in `contract.json` |
| Call only the six reading tools | an allow-list by name in the client **and** `readOnlyHint` checked in the reader's answer; the two must agree |
| The reader holds the line too | a token without `write` cannot write: fixtures 02 and 04 call the writing tools and the reader refuses, with the note list unchanged |
| The token never leaves the Hub's process | stored in the person's private storage, apart from any other key; never sent to the page, never logged, never in a report. The page gets the `token_id`, which is what the owner sees on the reader |
| One call at a time, on the person's action | no timer, no parallel call (sections 7 and 8) |
| Stop on `401`, on a pin mismatch and on `429` | section 8 |

**The step after, on approval only.** Writing from the Hub means pairing again with `write` (the owner sees it on the reader's screen), and each write shown to the owner before it is sent. The first candidate is the list of habits (`pb_habit_setup`), the only Pocket Habit setting RC5 and RC6 can take over the network; see [pocket-habit-engine.md](pocket-habit-engine.md). Nothing of this is built or approved.

## 11. Planned, not built

| Tool or change | Why | Needs |
|---|---|---|
| A read-only status tool: firmware version, idle setting and time left, clock set or not, free memory, card present | the Hub cannot explain « why did it stop » or « how long is left » today | a firmware change, then a run on the reader |
| Read-only tools for a Pocket Habit profile (the one in use, a check of a candidate) | the Hub should show what the reader uses, and ask the reader to judge a profile before any install | a firmware that knows profiles ([pocket-habit-engine.md](pocket-habit-engine.md)) |
| An install tool for a profile, naming the digest of the profile it replaces | the write path, behind `habits` and `write`, and a « yes » pressed on the reader for each install | the owner's approval, then the same |
| Fix the four defects of section 9 | a truthful `tools/list` and refusal texts | a firmware change |
| Token rotation without pairing again | a stored token that never expires is a standing risk on the computer | a design; not started |
| A request by which a client gives its own token back | « Forget this reader » on the Hub can only drop its own copy today: the token stays valid until the owner removes the agent on the reader | a firmware change |
| The permissions each tool needs, in `tools/list` itself | today they are only in `contract.json` (`tools[].needs`) | a firmware change |

## 12. Never run on a reader

Every item here is a reason not to say « it works on the reader »:

1. Anything of RC6: the image was never installed. The idle stop, the larger header limit, the portal on the same port.
2. Pocket Hub's own client: it does not exist yet; this contract was replayed against the simulator only.
3. Protocol 2026-07-28 on the reader.
4. mDNS from the owner's computers, in particular from Windows.
5. Keep-alive, and what a second client does to a first one in the middle of a call.
6. Answer sizes and memory for the largest lists (4,000 notes, 90 days).
7. The back-off as seen from a real network, where several computers behind one router can share an address only if the router translates addresses inside the network (unusual at home; not checked).

## 13. The contract kit

| Piece | Path |
|---|---|
| Facts | `contracts/reader-mcp/1/contract.json` |
| Exchanges | `contracts/reader-mcp/1/fixtures/01` to `06` |
| Probe | `test/e2e/reader_mcp_contract.py`, run by `test/e2e/reader_mcp_contract.sh` in `make e2e` |
| Checks of the files and of the probe, without a server | `test/tools/test_reader_mcp_contract.py`, in `make test` |

The simulator (`tools/pbsim`) serves the reader's own libraries, the nine tools included since this loop (it served six before: the habit tools were not registered). `--clock YYYY-MM-DDTHH:MM` fixes the reader's time so that answers with dates can be compared.

The probe refuses to talk to anything but this computer. It is the reference for the exchange and a test for a mock; a session with the owner's reader is the owner's to decide, with a client that asks for `read` only.
