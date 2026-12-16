# Backlog · Pocket Brain

In order. Items need the owner's go before they start. Device writes need a new explicit authorisation for that exact action.

1. **Owner:** second independent full backup read (CrossPoint web debug tool or esptool), compare SHA-256 with the first; keep both private.
2. **Owner decision:** confirm D-002 (MIT), D-009 (GPLv3 binary), D-011 to D-018.
3. Restore procedure: document the exact restore path for the backup and decide with the owner when to test it (a write, needs authorisation).
4. Loop 004: device MCP server over HTTPS with a self-signed P-256 certificate pinned in the pairing QR (D-018); pairing screen (QR, approve/deny, token list, revoke); mDNS `_pocketbrain._tcp`.
5. Loop 004: tokens in NVS (hashes only), failed-auth rate limit, CrossPoint's unauthenticated web routes guarded while the agent server runs.
6. Loop 004: `pbsim` over HTTPS with the same certificate code, e2e with `curl --pinnedpubkey`.
7. Loop 005: release candidate (artifacts, hashes, GPLv3 source bundle, flash and rollback procedure, known limits, pre-flash checklist).
8. Measure the index size and build time for 1 000 synthetic notes on the host; on the device after the first install.
9. Tunnel: validate the chain with the official `tunnel-client` on the computer; then an on-device HTTPS loop for the prototype message layer (D-014); validate fixtures against `openapi.json` in CI.
10. V2: compact semantic index on microSD; embeddings and PARA classification by a remote API or the Second Brain archivist.
11. EPUB and Calibre (CrossPoint already reads EPUB); BLE keyboard.
