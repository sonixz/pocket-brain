# Contract · Pocket Hub ↔ the reader's MCP server (agent B)

What Pocket Hub 0.10.0 (Loop 025) expects of the reader's MCP server, and what it asks agent B. Written by the Hub stream from agent B's code as read on 2026-12-18 (`lib/pb_mcp`, `docs/security-tls-secrets.md`), without changing it. To be handed to agent B through the owner.

**Status.**

- **What this contract was read from.** It describes the code, not a measured reader.
- **What the Hub has tested.** It talks to its simulated reader (`hub/pocket_hub/mcp_sim.py`), and to a local HTTPS server that gives the same answers.
- **What is not known.** Whether RC5 on the reader serves any of it is unknown, and RC6 never ran on a reader.

## What the Hub relies on (established from the code)

| # | Item | Value the Hub uses | Where in agent B's code |
|---|---|---|---|
| R1 | Transport | HTTPS, port 8765, TLS 1.2 or newer | `lib/pb_mcp`, `docs/security-tls-secrets.md` |
| R2 | Identity | a self-signed certificate; the pin is base64 of SHA-256 over the SubjectPublicKeyInfo. The Hub accepts it with or without the `sha256//` prefix, standard or URL-safe base64 | same |
| R3 | Pairing text | `pocketbrain://pair?host=<name>.local&port=<n>&code=<8 of A-Z2-7>&pin=<pin>[&ip=<IPv4>]` | pairing screen |
| R4 | Discovery | `GET /.well-known/pocket-brain` answers 200 without a token: `name`, endpoints, protocol versions, `pairing_open`, `tls_pin` | `server` |
| R5 | Pairing request | `POST /pair {code, client_name, scopes}` → 202 `{request_id, poll}`; 403 wrong code; 409 already requested or no session; 410 expired | `pairing.cpp` |
| R6 | Pairing result | `GET /pair/<request_id>` → 200 `{status: pending}`; 200 `{status: approved, token, token_id, scopes: "read[,…]", mcp_url}`, the token given once; 403 denied; 410 expired; 404 unknown | `pairing.cpp` |
| R7 | MCP | `POST /mcp`, JSON-RPC 2.0, `Authorization: Bearer <token>`, `MCP-Protocol-Version: 2025-11-25`, `initialize` then `tools/list` and `tools/call` | `server.hpp` |
| R8 | Read tools | `pb_memory_search {query, limit 1–20}`, `pb_read_note {path}`, `pb_list_notes {folder: Inbox, Projects, Areas, Resources or Archives; limit}`, `pb_list_places {}` | tools |
| R9 | Scopes | `read`, `write` (`pb_capture_note`), `habits` (`pb_habit_*`); `tools/list` hides the tools a token cannot call | `tokens.hpp`, tools |
| R10 | Refusals | 401/403 for a missing or revoked token, 429 after failed attempts (AuthRateLimiter) | `server` |
| R11 | Idle stop | the server stops after 15 minutes without an authenticated request; the token survives (D-054, proposed) | `instructions` of `initialize` |

The Hub never calls a tool outside R8 and asks for `read` only.

## Answered by agent B: contract reader-mcp/1 (2026-12-18)

Agent B published the reader's contract on its own branch. Commit `96149cd`, branch `am/pocket-brain-habit-engine-mcp-contract`, file `contracts/reader-mcp/1/contract.json`. It comes with 73 exchanges recorded from pbsim, the audit `docs/reader-mcp.md`, and a probe in `test/e2e/reader_mcp_contract.py`. What it settles for the Hub, as agent B states it, from the code:

| Point | reader-mcp/1 says | Pocket Hub 0.10.0 |
|---|---|---|
| Connections | one TLS connection at a time on the reader; one request per connection, never in parallel, no polling timer; about 0.4–0.5 s per call (measured on RC2.1) | one request per connection, one at a time per owner click; pairing polls every 3 s and gives up after 125 s, the reader's 120 s window (agent B: polls never count as failures for the back-off; a handshake takes about 45 KB of the reader's RAM while it lasts) |
| `Origin` header | any request with one gets 403 `forbidden_origin` | the Hub's Python process sends none; the page never calls the reader |
| Session | none; `initialize` optional; protocol 2025-11-25 measured on the reader | the same |
| Tool errors | HTTP 200 with `result.isError`; protocol errors are JSON-RPC errors | `isError` is shown as « the reader answered with an error » |
| Pairing | token given once, 60 s to pick it up; `client_name` 1–48 printable ASCII; ask `read` only, `habits` only on the owner's tick, never `write` | asks `["read"]`, name « Pocket Hub (read-only) »; keeps the `scopes` text with the token |
| Back-off | 5 free failures per address, then 429 with Retry-After (1 s doubling to 5 min); a valid token from that address gets 429 too; on 401 stop and tell the person | 429 becomes `too_many`, 401 becomes `token_refused`; nothing retries in a loop |
| Read tools | six: `pb_list_places`, `pb_memory_search`, `pb_read_note`, `pb_list_notes`, `pb_habit_checkins`, `pb_habit_summary`; check the name against the list AND `readOnlyHint` | the first four only (the two habits tools need the `habits` scope the Hub does not ask); callable = in the Hub's list AND `readOnlyHint` true, checked again before each call (since this follow-up) |
| Known defect | `tools/list` offers `pb_habit_log` and `pb_habit_setup` to a habits-without-write token | not reachable: the Hub never asks for `habits` and never calls those names |
| Availability | the server exists only while Pocket Brain is open on the reader; RC6 stops it after 15 quiet minutes by default; « no answer » is the normal state | the page says « no answer: open Pocket Brain on the reader » |
| `mcp_url` | names `pocketbrain.local`; keep the IP the owner gave | the Hub ignores `mcp_url` and keeps its target |
| Revocation | by the owner, on the reader, one agent at a time; then 401 | « Forget » names the `tk_…` id the owner sees in the reader's list |
| New identity | a lost identity makes a new key and forgets every token | a changed pin drops the Hub's token |

The Hub's simulated reader has not yet been replayed against those 73 exchanges. That is the next check: agent B's probe can drive a mock with `--device-cmd`.

## What the Hub asks agent B (questions, nothing assumed)

Agent B answered all seven on 2026-12-18 (message to this session, from the code of `96149cd`):

1. **Client self-revoke:** no route or tool; revocation is the owner's, on the reader (Pocket Brain lists agents by name and `tk_…` id; a second press revokes). « A request by which a client gives its own token back » is added to `planned_not_built`; it needs firmware.
2. **Scopes in `tools/list`:** not today; `contract.json` gives `tools[].needs` and `tools[].listed_with`. A `_meta` with the needed permissions is planned. The Hub's allow-list plus `readOnlyHint` is the guard.
3. **Idle stop:** no field says how long is left (a status tool is planned).
4. **RC5:** serves `/mcp` and `/pair` (measured 2026-12-17); RC6 adds the idle stop and the portal.
5. **Protocol:** 2025-11-25 with a plain `initialize` is kept.
6. **mDNS name:** always `pocketbrain.local`, a firmware constant.
7. **Pin change:** the reader drops every token itself when it makes a new identity; the Hub drops its copy and asks for a new pairing after the owner checks the new pin on the reader's screen. Never run on a reader.

The questions as first asked:

1. **Revoke from the client.** Can a client revoke its own token, e.g. `POST /pair/revoke` with its Bearer? Until then « Forget » on the Hub only drops the local copy, and the owner must revoke on the reader. Is there a reader screen listing tokens with a revoke action (`TokenStore::revoke` exists)?
2. **Scopes in `tools/list`.** Could each tool say its scope (e.g. `_meta.scope`), beyond `annotations.readOnlyHint`? The Hub filters on its own allowlist anyway.
3. **Idle stop.** How does a client know the server stopped? It currently sees a refused connection. Could `/.well-known` say how long is left?
4. **RC5.** Does the RC5 firmware on the owner's reader serve `/mcp` and `/pair` at all, or only RC6? The Hub's real mode says « no answer » in that case.
5. **Protocol version.** The Hub sends 2025-11-25 with a plain `initialize`. Is that kept on RC6?
6. **mDNS name.** Is it always `pocketbrain.local`, or `<name>.local` from Settings? The Hub accepts any `<label>.local`.
7. **Pin change.** When the reader makes a new key, the Hub drops its token. Does the reader also revoke every token, or must the owner do it?

## What the Hub promises the reader

- **Who it talks to.** Private IPv4 addresses only (10/8, 172.16/12, 192.168/16, 169.254/16), and only after the pin matched.
- **How fast it calls.** One request at a time per owner click. Polling during pairing is every 2 s, for 5 minutes at most.
- **What it never does.** It never writes, never uses a habits tool and never uses USB MCP. It never sends the token to anyone but the reader.
- **How it names itself.** Its `client_name` is « Pocket Hub (read-only) ».
