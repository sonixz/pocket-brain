# Backlog · Pocket Brain

In order. Items need the owner's go before they start. Device writes need a new explicit authorisation for that exact action.

1. **Owner:** second independent full backup read (CrossPoint web debug tool or esptool), compare SHA-256 with the first; keep both private.
2. **Owner decision:** confirm D-002 (MIT), D-009 (GPLv3 fork binary), D-011 to D-014.
3. Restore procedure: document the exact restore path for the backup and decide with the owner when to test it (a write, needs authorisation).
4. CrossPoint fork (Loop 003): Pocket Brain activity (server screen, pairing QR code, approve/deny, token list), routes on CrossPoint's web server, mDNS `_pocketbrain._tcp`, microSD `NoteSink`; build and measure in CI.
5. Protect CrossPoint's unauthenticated web routes while the MCP server runs.
6. More notebook tools: `pb_list_notes`, `pb_read_note`, `pb_search` (bounded), with the Loop 001 path guard.
7. Failed-auth rate limit; token persistence in NVS.
8. TLS on the device with a pinned certificate in the pairing QR code (D-013), measured on the hardware.
9. Tunnel: validate the chain with the official `tunnel-client` on the computer; then an on-device HTTPS loop for the prototype message layer (D-014); validate fixtures against `openapi.json` in CI.
10. V2: compact semantic index on microSD; embeddings and PARA classification by a remote API or the Second Brain archivist.
11. EPUB and Calibre (CrossPoint already reads EPUB); BLE keyboard.
