# Roadmap

Pocket Brain is built in loops (see [LOOP.md](LOOP.md)). Each loop is reviewed and accepted by the owner before the next starts. This roadmap is a plan, not a promise. Dates are not set.

| Loop | Theme | Main outcome | Hardware actions |
|---|---|---|---|
| **001** | Foundation and audit | Public repo, docs, host-tested core, `pbcard`, non-destructive hardware audit, backup and recovery plan | None (inventory only) |
| 002 | UI and storage | Decide CrossPoint reuse or fork on evidence; e-ink UI to browse PARA places; read and capture notes on microSD; host simulator for screens | First flash **only** after the recovery plan is validated and the owner authorises it |
| 003 | MCP over USB | Device-side JSON-RPC over USB CDC; host bridge exposing an MCP stdio server (`list_places`, `search`, `read_note`, `capture`) | Device connected through usbipd in WSL |
| 004 | MCP over Wi-Fi and sleep | MCP over HTTP on the LAN or the device access point, pairing token, read-only by default, deep sleep and battery measurements; gateway module through MCP Tunnel Manager | — |
| 005 | Reader | Simple EPUB reader (DRM-free only) and Calibre import into `Resources/` | — |
| 006 | Keyboard and sync | Optional BLE keyboard; sync with a Second Brain archivist | — |

## Principles that shape the order

1. **Recovery before features.** No firmware is written to a device before a verified full backup exists and the restore path has been tested.
2. **Local-first.** Every feature works without a network. Network access is opt-in, local and read-only by default.
3. **Small RAM, bounded work.** The first target may have about 380 KB of usable RAM. Every parser and buffer has a hard limit.
4. **Public by design.** The repository never holds personal data, dumps, books, credentials or hardware identifiers.
