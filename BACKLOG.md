# Backlog · Pocket Brain

In order. Items need the owner's go before they start. Device writes need a new explicit authorisation for that exact action. Done items are in [loops/TRACKER.md](loops/TRACKER.md); the gates are in [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §6.

1. **Owner decision:** confirm D-015 to D-026, D-027 is accepted. D-016 and D-025 matter first, for the device writes. Also still open: D-002 (MIT), D-009 (GPLv3 binary), D-011 to D-014.
2. **Gate 1, restore test (authorisation 1):** write `x4-fourth.bin` over the whole flash, verify it, and check that the stock reader starts as before. Commands: [docs/flash-procedure.md](docs/flash-procedure.md) §4b.
3. **Gate 2, install RC1 (authorisation 2):** only after gate 1 worked. `firmware.bin` at 0x10000, then the first-run checks and measures: TLS heap, key generation time, index time, screens.
4. Recovery path: confirm, without a write, whether holding the Left button (GPIO0) at power-on enters download mode. Needs its own authorisation, because it resets the device.
5. Measure the index size and build time for 1 000 synthetic notes on the host; on the device after the first install.
6. Tunnel: validate the chain with the official `tunnel-client` on the computer; then an on-device HTTPS loop for the prototype message layer (D-014); validate fixtures against `openapi.json` in CI.
7. Dependabot PRs #1 (`actions/checkout` 4 → 7, CI green) and #2 (`gitleaks-action` 2 → 3, CI red on an old base, needs a rebase); owner to merge or close.
8. `C:\Backup` closed to other local accounts (recommended, owner).
9. V2: compact semantic index on microSD; embeddings and PARA classification by a remote API or the Second Brain archivist.
10. EPUB and Calibre (CrossPoint already reads EPUB); BLE keyboard.
