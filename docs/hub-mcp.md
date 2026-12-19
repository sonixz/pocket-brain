# « MCP / My device »: Pocket Hub reads the reader over Wi-Fi

How Pocket Hub reaches the X4 Pro's MCP server on the home network, read-only, and what it never does. The design is D-074 and D-075 (proposed); built in Loop 025 (Hub 0.10.0).

**Status, plainly.**

- **Simulated by default.** The panel starts with a simulated reader that answers in memory, with the same contract as the reader.
- **The real path is built and tested against a local HTTPS server.** That server uses a certificate made at test time and plays the reader's answers.
- **It has never reached the owner's reader.** Whether RC5 on the reader serves MCP was never measured by the Hub, and RC6 never ran on a reader.
- **The first real pairing is the owner's.** It happens on their click, and they approve it on the reader's screen.

## In one paragraph

In Device, below « My device », a panel titled **MCP / My device · over Wi-Fi** asks which reader to use: **Simulated reader** or **My real reader, on the home Wi-Fi**.

1. **Set the reader's address (real mode).** The owner pastes the text under the reader's pairing QR code (`pocketbrain://pair?…`). They can also type the address, the port and the pin, or look up `pocketbrain.local`.
2. **Pair.** They type the 8-character code the reader shows and approve « Pocket Hub (read-only) » on the reader. The Hub asks for the `read` scope only.
3. **Keep the token.** The reader gives its token once. The Hub keeps it protected on this computer and never shows it.
4. **Use the panel.** The owner can then test the connection, list the reader's tools, and call one of the four read tools. Each answer is shown as text, tagged **Simulated answer** or **Real answer from your reader**.
5. **Forget the token.** « Forget this Hub's token » drops it here and names its id, so the owner can revoke it on the reader too.

## Architecture

```mermaid
flowchart LR
  page["Page (app.js, core.mjs)<br/>never sees the token"] -->|"POST /api/mcp/*<br/>launch key, Origin check"| server["server.py"]
  server --> svc["reader_mcp.py<br/>ReaderMcp: modes, read-only allowlist, journal"]
  svc -->|simulated| sim["mcp_sim.py<br/>SimulatedReader, in memory"]
  svc -->|real| link["mcp_link.py<br/>PinnedHttps: private IPv4 only,<br/>pin checked before any byte"]
  link -->|"HTTPS :8765, Wi-Fi"| reader["X4 Pro<br/>lib/pb_mcp (agent B)"]
  svc --> store["secret_store.py<br/>reader-mcp-token: DPAPI on Windows"]
```

- **The page asks the Hub, never the reader.** Its CSP allows `connect-src 'self'` only.
- **`reader_mcp.py`** chooses the mode and refuses any tool outside the read allowlist before a request is made. It keeps a journal of events, held in memory only: never the token, never an answer's text.
- **`mcp_link.py`** is the only module that may open a socket to the reader (`tests/test_safety.py`).
  - It dials only 10/8, 172.16/12, 192.168/16 or 169.254/16 (IPv4), or a `.local` name that resolves into them.
  - It does the TLS handshake without a certificate authority, then hashes the reader's public key (SPKI SHA-256). It compares that hash with the pin before sending a byte. A different key closes the connection, and nothing is sent (`wrong_pin`).
  - It knows four requests only: `GET /.well-known/pocket-brain`, `POST /pair`, `GET /pair/<id>`, `POST /mcp`. Each answer is capped at 256 KB.
- **`secret_store.py`** keeps one file per secret under `<data>/secrets`. On Windows each file is protected with DPAPI for the current user, the entry's name as extra entropy. Elsewhere it is a 0600 file, and the store says it is **not encrypted**. This is the one module allowed to use `ctypes`, for `crypt32` and `kernel32.LocalFree` only.

## The contract the Hub uses

Read from agent B's code (`lib/pb_mcp`, `docs/security-tls-secrets.md`) at Loop 025. The full list, with questions, is in [contracts/hub-reader.md](contracts/hub-reader.md).

| Step | Request | Answer the Hub expects |
|---|---|---|
| Find the reader | `GET /.well-known/pocket-brain` | 200: name, endpoints, protocol versions, `pairing_open`, `tls_pin` |
| Ask to pair | `POST /pair {code, client_name: "Pocket Hub (read-only)", scopes: ["read"]}` | 202 `{request_id, poll}`; 403 wrong code; 409 already asked or no pairing session; 410 expired |
| Wait for the owner | `GET /pair/<request_id>` every 3 s, at most 125 s (the reader's 120 s window) | 200 pending; 200 approved with `token` (once, 60 s to pick it up), `token_id`, `scopes`; 403 denied; 410 or 404 expired |
| Say hello | `POST /mcp initialize`, `MCP-Protocol-Version: 2025-11-25`, Bearer | `serverInfo`, `instructions` (the idle-stop rule) |
| List tools | `POST /mcp tools/list` | the tools this token may call, with `annotations.readOnlyHint` |
| Read | `POST /mcp tools/call` with one of `pb_list_places`, `pb_list_notes`, `pb_memory_search`, `pb_read_note` | `content` text, `isError` |

401 and 403 from `/mcp` become `token_refused`, and the page says to pair again. 429 becomes `too_many`.

## The token, step by step

- **Where it comes from.** The reader shows it to nobody: it hands it once to the client whose pairing the owner approved on the reader's screen.
- **Where it lives.**
  - Real mode: in `secret_store` under `reader-mcp-token`.
  - Simulated mode: in memory only.
  - `reader-mcp.json` keeps the address, the pin, the token's id and its scopes, never the token.
- **Where it goes.** In the `Authorization` header of requests to the pinned reader, and nowhere else. It never goes to the page, a log, the journal, the config file or any AI provider.
  - `test_pair_and_read_over_pinned_https` and `test_simulated_flow_over_http_and_the_token_never_in_an_answer` search every answer and every file for it.
  - The browser test searches the page for it.
- **It stays apart from the AI key.** It is a separate entry from `openai-api-key`, which is reserved for the AI Builder. The builder must never read `reader-mcp-token` ([contracts/hub-ux.md](contracts/hub-ux.md)).
- **Rotation.** « Forget this Hub's token » drops it here and names its id, for revoking on the reader. There is no request by which a client gives its own token back (agent B, reader-mcp/1; planned, needs firmware). Revocation is the owner's: on the reader, Pocket Brain lists the paired agents by name and token id, and a second press on one revokes it; the token then gets 401. The page says exactly that. A forgotten token stays valid on the reader until it is revoked there. Pairing again gives a new token.
  - A new pin (the reader made a new key) also drops the old token.
  - When the reader makes a new identity it drops every token itself (agent B, from `PocketBrainService.cpp`).
- **Read-only first.** The Hub asks for `read`. If the reader grants more, the page says so and still calls read tools only.

## Tests and their limits

| What | How | Where it runs |
|---|---|---|
| Simulated flow: pair pending/approved/denied/expired, wrong code, test, tools, read, revoked token, stopped reader | `SimulatedTests` | WSL, Windows |
| Only read tools, only known arguments, before any request | `test_only_read_tools_and_known_arguments_are_sent`, HTTP 403 `not_read_only` | WSL, Windows |
| Home network only; pairing text parsed; four requests only | `LinkRulesTests` | WSL, Windows |
| Real path: pinned HTTPS against a local server with an EC P-256 certificate made by `openssl` at test time; pin equals openssl's own SPKI hash; wrong pin sends nothing; new pin drops the token | `RealPathTests` (skipped without openssl; Git for Windows provides one) | WSL, Windows |
| DPAPI protects the value; the file does not hold it in clear | `test_dpapi_protects_the_value_on_windows` | Windows |
| 0600 file said « not encrypted » | `test_without_dpapi_the_file_is_private_and_says_not_encrypted` | WSL |
| The token in no answer, file, journal or page | HTTP, real-path and browser tests | WSL, Windows |
| The panel end to end in Chromium (pair, approve, test, tools, read, forget; a public address refused in French) | `test_the_reader_link_*` | WSL, Windows |

**Limits.**

- **No test talks to a reader.** The local server plays the simulated reader's answers over real TLS. A real reader may differ: the protocol version, its answers to `initialize`, mDNS on the owner's network, or Windows' firewall asking about the Hub.
- **`pocketbrain.local` relies on the system's mDNS.** Windows 10 and 11 resolve `.local` names, but some networks block mDNS. Typing the address always works.
- **A reader that stops its server** after 15 minutes without an authenticated request (D-054, proposed) answers nothing. The page says « no answer », and the owner opens Pocket Brain on the reader again.
- **The Hub does not keep an MCP session.** Each call is one HTTPS connection.
- **Only IPv4 for now.** An IPv6 link-local address is refused.
- **The page follows agent B's interface notes** (`docs/hub-reader-interface-needs.md`, commit `fef77b6` on its branch):
  - a countdown while the owner approves;
  - « the reader answered at <time> », never « connected »;
  - the token id to find this computer in the reader's list;
  - no battery, memory or time-before-stop, since the reader has no tool for them.
- **One gap.** After a 429 the page says « try again in a minute », not the reader's `Retry-After` seconds.

## Open questions

- Agent B answered every question (reader-mcp/1, commit `96149cd`, and a message of 2026-12-18, summarised in [contracts/hub-reader.md](contracts/hub-reader.md)). Client self-revoke and scopes in `tools/list` are planned there, not built. The Hub's mock has not yet been replayed against agent B's recorded exchanges (fixtures 01, 02, 05, 06, group `protocol`).
- The owner: the DPAPI choice (D-075), and whether the panel should start in real mode once a reader has been paired.
