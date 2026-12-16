# Roadmap

Pocket Brain is built in loops (see [LOOP.md](LOOP.md)). Each loop is reviewed and accepted by the owner before the next starts. This roadmap is a plan, not a promise. Dates are not set.

| Loop | Theme | Main outcome | Hardware actions |
|---|---|---|---|
| **001** | Foundation and audit | Public repo, docs, host-tested core, `pbcard`, non-destructive hardware audit, backup and recovery plan | None (inventory only) |
| **002** | X4 Pro retarget and MCP slice on the host | Authenticated MCP over HTTP (tokens, device-confirmed pairing, 2026-07-28 + 2025-11-25), `pbsim`, e2e test in CI, X4 Pro firmware build, ESP32-S3 resources, TLS/secrets risks, tunnel study and prototype, CrossPoint/GPL plan | None (one authorised read-only security query; owner-made backup) |
| 003 | CrossPoint fork | Pocket Brain activity and routes inside a CrossPoint fork; notes on microSD; measured flash and heap | First write **only** after a second backup read, a documented restore and a new authorisation |
| 004 | Hardening and remote | TLS with pinned certificate, rate limits, more tools; tunnel through the official client, then native | — |
| 005+ | V2 | Compact semantic index on microSD, embeddings and PARA classification via remote API or archivist | — |

## Principles that shape the order

1. **Recovery before features.** No firmware is written to the device before a verified full backup exists and the restore path is known.
2. **Local-first.** The notebook works without a network. Network access is opt-in, per agent, read-only by default.
3. **Bounded work.** Every parser and buffer has a hard limit, even with 8 MB of PSRAM.
4. **Public by design.** The repository never holds personal data, dumps, books, credentials or hardware identifiers.
