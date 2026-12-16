# Study: a native C++ OpenAI Secure MCP Tunnel client on the device

> Loop 002 · Read: 2026-12-15 · Last reviewed: 2026-12-15
> The owner asked to "vérifier protocole réel et exigences, ne pas supposer compatibilité". Every claim below is marked **Established** (read in the cited source), **Prototype** (built and unit-tested here, never run against the service) or **Unknown**.

## 1. What the tunnel is

**Established** ([OpenAI guide](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels), [openai/tunnel-client](https://github.com/openai/tunnel-client)):

- A Secure MCP Tunnel lets ChatGPT or the OpenAI API reach an MCP server that has **no inbound port**. A tunnel client next to the server makes **outbound HTTPS** requests to `api.openai.com`.
- The official client `openai/tunnel-client` is open source (Apache-2.0). It forwards commands to a Streamable HTTP MCP server or to a stdio server.
- The wire protocol is published for "authors of tunnel clients in any language" ([protocol.md](https://github.com/openai/tunnel-client/blob/master/docs/protocol.md)) with a machine-readable contract ([openapi.json](https://github.com/openai/tunnel-client/blob/master/docs/openapi.json)).

## 2. The wire protocol in one picture

```mermaid
---
title: Tunnel long-poll loop (scope: one device as its own tunnel client, prototype) · Last reviewed: 2026-12-15
---
sequenceDiagram
  participant C as ChatGPT or OpenAI API
  participant O as OpenAI tunnel service
  participant D as Pocket Brain device
  participant M as pb_mcp McpServer
  D->>O: GET /v1/tunnels/ID/poll, Bearer tunnel key
  C->>O: MCP request for the tunnel
  O-->>D: 200 commands list, or 204 when idle
  D->>M: handle the jsonrpc message as the tunnel principal
  M-->>D: JSON-RPC result
  D->>O: POST /v1/tunnels/ID/response, X-Tunnel-Shard-Token header
  O-->>C: MCP result
```

The diagram shows why the tunnel suits a device behind a home router: every connection starts from the device, so nothing listens on the internet. It also shows where Pocket Brain plugs in: the message from the poll goes straight into the same `McpServer` the LAN endpoint uses, under one principal that the owner grants to the tunnel. It leaves out retries, routing hints and notification streaming.

**Established facts from the contract:**

| Item | Value |
|---|---|
| Auth | `Authorization: Bearer <tunnel-api-key>` on every request |
| Poll | `GET /v1/tunnels/{tunnel_id}/poll?limit=&timeout_ms=` → `200 {"commands":[…]}` or `204` |
| Command | `request_id`, `shard_token`, `created_at` required; `command_type` is `jsonrpc` (default) or `session_termination`; `channel` (default `main`); `response_timeout` such as `"15s"`; multi-valued `headers`; raw `jsonrpc` object |
| Response | `POST /v1/tunnels/{tunnel_id}/response`, header `X-Tunnel-Shard-Token` (required, never in the body); body `request_id`, `resp_code` (required), `channel`, `resp_json`, `resp_headers`, `resp_type` ∈ `jsonrpc_response`, `jsonrpc_notify`, `notify_ack`, `session_termination_response` |
| Diagnostics headers | `X-Tunnel-Client-Name`, `X-Tunnel-Client-Version`; optional `X-Tunnel-MCP-Server-Info` (compact JSON, v1 or v2) |
| Versioning | `X-Tunnel-Client-Wire-Protocol-Version: 2026-08-25` is optional; "A missing header means legacy/backfill semantics" |
| Errors | `204` is normal; retry `429`/`5xx` with backoff and jitter, honour `Retry-After`; `401`/`403` need operator action; `404` on a response is terminal; `409` is `wrong_cluster` routing correction (opt-in capability `wrong-cluster-v1`) |
| Limits | Rate and size limits apply (600 requests/min, 10 MiB per message, 120 s deadline were documented when read) |

## 3. What was built (prototype)

`lib/pb_mcp/include/pb/mcp/tunnel.hpp` and `src/tunnel.cpp` implement the **message layer only**:

| Function | Behaviour | Tested |
|---|---|---|
| `parse_poll_response` | Decodes the command list; ignores unknown fields; skips commands without `request_id` or `shard_token`; defaults `command_type` to `jsonrpc` and `channel` to `main`; keeps multi-valued headers | Yes, fixtures shaped like the published examples |
| `parse_response_timeout` | `ns`/`us`/`ms`/`s`/`m`/`h`; `0s` = immediately expired; invalid → fail open | Yes |
| `handle_command` | `jsonrpc` → runs the message through `McpServer` as the tunnel principal; `202` becomes `notify_ack`; results become `jsonrpc_response` with `resp_json`; `session_termination` → `204 session_termination_response` (Pocket Brain has no sessions); unknown types → nothing is posted | Yes |
| `control_plane_headers` | Bearer key, client name and version, server-info v1 `{"version":1,"channels":[{"name":"main"}]}`. The wire-version header is **not** sent, on purpose: Pocket Brain does not yet implement the newer contract | Yes |

186 host checks pass, including these. **Nothing was sent to OpenAI.** No API key was used or stored.

## 4. What is missing for a working device client

| Gap | Effort | Notes |
|---|---|---|
| HTTPS client to `api.openai.com` | Medium | Arduino-ESP32 `NetworkClientSecure` (mbedTLS, Apache-2.0) with the public CA bundle; one long-poll connection plus one for responses |
| Backoff, `Retry-After`, `401/403` stop, `404` terminal | Small | Pure logic, testable on the host |
| `wrong-cluster-v1` routing hints | Medium | Optional capability; only advertise it once implemented |
| Fixture validation against `openapi.json` in CI | Small | The checklist in protocol.md asks for it |
| Provisioning the tunnel API key on the device | Owner decision | Stored in clear in NVS (no flash encryption, D-007). Must be a dedicated, restricted key |
| A test tunnel on the owner's OpenAI account | Owner action | Needs a tunnel id and key from the OpenAI dashboard |

## 5. Feasibility verdict

| Question | Answer | Status |
|---|---|---|
| Is the protocol open enough to write a C++ client? | Yes: plain HTTPS + JSON, documented for any language, with an OpenAPI contract | Established |
| Does the device have the resources? | Likely: one TLS client session (≈30–50 KB heap, PSRAM possible) and small JSON messages; see [esp32s3-resources.md](esp32s3-resources.md) | Estimate |
| Does OpenAI support third-party or embedded clients? | **Not stated.** The docs neither forbid nor endorse it; the official client is the supported path | Unknown |
| Is the protocol stable? | It is versioned (wire version, capabilities) and changes additively, but it is recent and evolving | Established (versioning) / Unknown (stability promise) |
| Simplest working path today | Run the official `tunnel-client` on the owner's computer, pointed at the device's LAN endpoint `http://pocketbrain.local:8765/mcp` with a Pocket Brain token in the forwarded Authorization header | Proposed, untested |

**Recommendation (proposed):** keep the native client as a Loop 004+ item. First validate the end-to-end chain with the official client on the computer, because it needs no device change. Only then port the message layer built here to an on-device HTTPS loop, once the owner provides a test tunnel and a restricted key.
