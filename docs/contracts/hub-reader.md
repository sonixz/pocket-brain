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

## What the Hub asks agent B (questions, nothing assumed)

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
