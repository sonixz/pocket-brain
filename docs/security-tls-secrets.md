# Security: tokens, TLS and secrets on the device

> Loop 002, rewritten in Loop 004 · Last reviewed: 2026-12-15
> Threat model for V1 (MCP over Wi-Fi on the local network) and for the OpenAI Secure MCP Tunnel study. Each claim is marked **Established**, **Proposed** or **Risk**.

## 1. What must be protected

| Asset | Where it lives | Impact if stolen |
|---|---|---|
| Agent bearer tokens (`pbt_…`) | Agent side: `~/.config/pocket-brain/<host>.token` (mode 600, written by `pb-pair`) and the MCP client's config. Device side: **only the SHA-256** of each token, in NVS namespace `pocketbrain` | A stolen token gives its scopes (read, or read + write) until the owner revokes it |
| Device TLS private key (EC P-256) | Device NVS namespace `pocketbrain`, made on the device the first time the screen opens; never sent, never logged | Someone holding it can impersonate the device to agents that pinned it |
| Wi-Fi credentials | Device NVS (CrossPoint stores them already) | Access to the owner's network |
| OpenAI tunnel API key (if the tunnel runs on the device) | Device NVS | Lets anyone register as the owner's tunnel client; possibly billed usage |
| Notes on the microSD | Card, plain FAT | Personal content |

## 2. Controls built in Loop 002 (established, tested)

| Control | Implementation | Test |
|---|---|---|
| One token per agent, revocable | `TokenStore`: 32 random bytes, `pbt_` + base64url; at most 16 tokens | `test_mcp.cpp` `test_tokens`; e2e step 7 |
| Hash-only storage | Only `sha256(token)` is stored; the state file never contains the token; pbsim writes it with mode 0600 | Unit test checks the JSON; e2e step 8 checks the file and its mode |
| Constant-time comparison | Every stored hash is compared, without early exit | Code review (`tokens.cpp`) |
| Read/write scopes | `tools/list` hides tools the token cannot call; a call anyway returns `isError: true` | Unit tests and e2e steps 4–5 |
| Pairing confirmed on the device | 8-character base32 code (40 bits) shown on screen (QR code), valid 2 min, 5 wrong tries close the session; the owner approves on the device and can lower the scopes; the token is delivered **once** and revoked if nobody collects it within 60 s | `test_pairing`; e2e steps 2 and 6 |
| No browser access | Any request with an `Origin` header that is not allow-listed gets 403 (DNS rebinding protection, as the MCP transport spec requires) | Unit test; e2e step 8 |
| Bounded input | Body ≤ 64 KB, capture ≤ 8 KB, client name ≤ 48 bytes, note path guard from Loop 001 | Unit tests |
| No token in logs | pbsim prints token **ids** only; the e2e test checks that the device log never contains the token | e2e step 2 |

## 3. TLS with a pinned certificate (built in Loop 004)

```mermaid
---
title: Pairing over pinned HTTPS (scope: Loop 004, pbsim tested; device compiled, not run) · Last reviewed: 2026-12-15
---
sequenceDiagram
  participant O as Owner at the device
  participant D as Device (HTTPS server)
  participant A as pb-pair on the computer
  O->>D: Pair
  D-->>O: QR text: host, port, code, pin, IP
  O->>A: copies the QR text
  A->>D: POST /pair over TLS, certificate checked against the pin
  D-->>O: agent name and permission
  O->>D: Approve
  A->>D: GET /pair/id, pinned
  D-->>A: token, once
  A->>A: token saved 0600, certificate saved
```

*How an agent gets its token without trusting the network. The pin travels from the device screen to the computer through the owner, not over Wi-Fi. Every request after that is checked against it, so a machine in the middle cannot pose as the device. Mid-transfer encryption is standard TLS 1.2 (device) or 1.3 (pbsim).*

| Control | Implementation | Status |
|---|---|---|
| Device identity | `pb_tls`: EC P-256 key and self-signed X.509 certificate (SAN `pocketbrain.local`, validity 2026–2045) made with mbedTLS on first use, stored in NVS | Established: host tests (27 checks); device code compiled, **not run** |
| Pin | Base64 SHA-256 of the certificate's SubjectPublicKeyInfo, the form `curl --pinnedpubkey` uses; equal to what OpenSSL computes | Established (test compares with the OpenSSL CLI) |
| Pin delivery | In the pairing QR text (`pin=`, URL-safe base64) and on the READY screen; also in `/.well-known/pocket-brain` (useful only after pinning) | Established (e2e) |
| HTTPS only | pbsim: mbedTLS server, TLS 1.2 minimum; device: ESP-IDF `esp_https_server` on port 8765; no plain HTTP listener | Established for pbsim (e2e: plain HTTP gets no answer, a wrong pin and an unpinned connection are refused); device compiled |
| One-command pairing | `tools/pb-pair.sh '<QR text>'`: pinned requests, token written 0600, certificate saved for Node-based MCP clients (`NODE_EXTRA_CA_CERTS`) | Established (e2e step 8b; README walkthrough run as written) |
| Failed-auth back-off | `AuthRateLimiter`: per client address, 32 entries, 5 free failures, then 1 s doubling to 5 min, `429` with `Retry-After`; applies to `/mcp` and `/pair` | Established (unit tests, e2e step 9) |
| No secrets in logs | Logs carry method, path and status only; `tools/check-log-secrets.sh` (run by `make test`) fails on any print statement that mentions tokens, keys, bodies or note text | Established |
| CrossPoint's unauthenticated web server | Never started from the Pocket Brain screen: the menu dispatch opens `PocketBrainActivity` and returns before CrossPoint's server would start | Established by code reading (`0002` patch); not run on the device |

**Limits (established):**
- `-k` in curl skips only the certificate-authority check; `--pinnedpubkey` still enforces the device key. MCP clients that cannot pin must trust the saved certificate instead (`NODE_EXTRA_CA_CERTS` for Node). That trust is by name (`pocketbrain.local`), so the name must resolve (mDNS, or a hosts entry with the IP from the QR text).
- If the device makes a new identity (NVS cleared or unreadable), every agent must pair again: the old pin no longer matches. Tokens are dropped at the same time.
- Generating the key the first time takes about a second on the ESP32-S3 *(hypothesis, not measured)*.
- ESP-IDF's mbedTLS here allocates from **internal RAM only** (`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`) with 16 KB records. One TLS session needs about 40–50 KB during the handshake *(hypothesis from ESP-IDF documentation)*. The server allows 2 open sockets. Measuring free internal RAM during a handshake is a first-install check.

## 4. Secrets at rest on the device

**Established:** the device has **Secure Boot disabled and Flash Encryption disabled**, with all eFuse key blocks empty (authorised read, 2026-12-15). Everything in flash (NVS) and on the microSD can be read by anyone with the device and a USB cable.

**Decision D-007 stays:** this project never burns eFuses or enables flash encryption, because it cannot be undone and it would break the owner's restore path.

Consequences (proposed):
1. Keep only **hashes** of agent tokens on the device (done). The device TLS key is in NVS in clear: someone with the device and a USB cable can read it and impersonate the device. If the device is lost, delete `~/.config/pocket-brain/<host>.*` on the computers and pair again with a new identity.
2. Wi-Fi credentials and a tunnel API key would be stored in clear in NVS. The device must be treated as holding them in clear: use a **dedicated, restricted** OpenAI project key for the tunnel, never a personal key, and rotate it if the device is lost.
3. The NVS encryption feature of ESP-IDF needs flash encryption or an HMAC eFuse key: both are excluded by D-007.
4. Notes on the microSD are not encrypted. That is the same as any e-reader.

## 5. Risks carried to the next loops

| Risk | Status | Next step |
|---|---|---|
| Physical access reads NVS (TLS key, token hashes, Wi-Fi password) | Accepted (D-007: no flash encryption) | Documented; owner re-pairs after a loss |
| TLS handshake heap on the device with CrossPoint loaded | Hypothesis: fits | Measure free internal RAM on first install (Loop 005 checklist) |
| Tunnel API key in clear in NVS | Design risk | Dedicated restricted key; owner decision before any tunnel prototype on the device |
| pbsim state on Windows drives (`/mnt/c` in WSL): drvfs ignores mode 0600 | Established (observed) | Keep pbsim state and `~/.config/pocket-brain` under the Linux home |
| Claude Code stores the bearer token in its own config when added with `--header` | Established (that is how `claude mcp add --header` works) | Documented in the README; revoke on the device if that file leaks |
| Pairing code over the air | Accepted: 40 bits, 2 minutes, 5 tries, back-off, owner confirmation on the device | — |

## Sources

- MCP specification, Streamable HTTP transport and security warnings (Origin validation): <https://modelcontextprotocol.io/specification>
- MCP authorization (optional, OAuth 2.1 when used): <https://modelcontextprotocol.io/specification/2025-11-25/basic/authorization>
- curl `--pinnedpubkey`: <https://curl.se/docs/manpage.html#--pinnedpubkey>
- mbedTLS 3.6.6 release and checksum: <https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.6>
- ESP-IDF HTTPS server: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/protocols/esp_https_server.html>
- ESP-IDF flash encryption and NVS encryption: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/flash-encryption.html>
