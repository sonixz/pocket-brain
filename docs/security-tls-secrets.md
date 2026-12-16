# Security: tokens, TLS and secrets on the device

> Loop 002 · Last reviewed: 2026-12-15
> Threat model for V1 (MCP over Wi-Fi on the local network) and for the OpenAI Secure MCP Tunnel study. Each claim is marked **Established**, **Proposed** or **Risk**.

## 1. What must be protected

| Asset | Where it lives | Impact if stolen |
|---|---|---|
| Agent bearer tokens (`pbt_…`) | Agent side: the agent's config. Device side: **only the SHA-256** of each token, in NVS or on the card | A stolen token gives its scopes (read, or read + write) until the owner revokes it |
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

## 3. Plain HTTP on the LAN: the main V1 risk

**Risk (established):** V1 serves `http://pocketbrain.local:8765/mcp` without TLS. Anyone who can sniff the Wi-Fi (an open network, a compromised device on the LAN, ARP spoofing) can read bearer tokens and notes in transit.

**Why V1 accepts it for now (proposed, owner to confirm):**
- The device serves only while the owner keeps the server screen open, on a home network.
- Tokens are per agent and revocable from the device.
- Write access is never the default.

**Options to close the gap, in order of preference (proposed):**

| Option | How | Cost on ESP32-S3 | Trust problem |
|---|---|---|---|
| A. TLS on the device with a self-signed certificate pinned at pairing | Device generates an ECDSA P-256 key on first boot (mbedTLS), shows the certificate fingerprint in the pairing QR code; agents pin it | One TLS server session: about 30–50 KB heap during the handshake (estimate, PSRAM possible); handshake about 0.2–1 s with ECDSA (estimate) | Agent clients must support a pinned or custom CA (`NODE_EXTRA_CA_CERTS`, `SSL_CERT_FILE`); most MCP clients refuse self-signed certificates by default |
| B. Host-side TLS proxy | The agent talks HTTPS to a proxy on the computer; the proxy talks plain HTTP to the device | None on the device | Does not protect the Wi-Fi hop |
| C. Outbound-only tunnel (OpenAI Secure MCP Tunnel) | The device opens an outbound HTTPS connection; nothing listens on the LAN | One TLS **client** session, standard public CA bundle | Needs an OpenAI API key on the device (see §4) |

Recommendation: keep V1 on the LAN with the controls above, and plan option A as soon as the device runs Pocket Brain, measured on the hardware. ESP-IDF's HTTPS server (`esp_https_server`, mbedTLS, Apache-2.0) avoids wolfSSL (GPL). *(Proposed.)*

## 4. Secrets at rest on the device

**Established:** the device has **Secure Boot disabled and Flash Encryption disabled**, with all eFuse key blocks empty (authorised read, 2026-12-15). Everything in flash (NVS) and on the microSD can be read by anyone with the device and a USB cable.

**Decision D-007 stays:** this project never burns eFuses or enables flash encryption, because it cannot be undone and it would break the owner's restore path.

Consequences (proposed):
1. Keep only **hashes** of agent tokens on the device (done).
2. Wi-Fi credentials and a tunnel API key would be stored in clear in NVS. The device must be treated as holding them in clear: use a **dedicated, restricted** OpenAI project key for the tunnel, never a personal key, and rotate it if the device is lost.
3. The NVS encryption feature of ESP-IDF needs flash encryption or an HMAC eFuse key: both are excluded by D-007.
4. Notes on the microSD are not encrypted. That is the same as any e-reader.

## 5. Risks carried to the next loops

| Risk | Status | Next step |
|---|---|---|
| Tokens in clear over Wi-Fi | Accepted for V1 on a home LAN (proposed) | TLS with pinned certificate (option A), measured on the device |
| CrossPoint's own web server has **no authentication** (file manager, settings) | Established (code read, 2026-12-15) | In the fork, protect it with the same tokens or turn it off while the MCP server runs |
| Tunnel API key in clear in NVS | Design risk | Dedicated restricted key; owner decision before any tunnel prototype on the device |
| No rate limit on `/mcp` | Open | A failed-auth counter per IP with a back-off |
| pbsim state file permissions on Windows drives (`/mnt/c` in WSL): drvfs ignores mode 0600, so the file is readable by other local users | Established (observed) | Keep pbsim state under the Linux home (e.g. `~/.local/share`) when running in WSL; it holds hashes only |
| Pairing code over the air | Accepted: 40 bits, 2 minutes, 5 tries, owner confirmation on the device | — |

## Sources

- MCP specification, Streamable HTTP transport and security warnings (Origin validation): <https://modelcontextprotocol.io/specification>
- MCP authorization (optional, OAuth 2.1 when used): <https://modelcontextprotocol.io/specification/2025-11-25/basic/authorization>
- ESP-IDF HTTPS server: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/protocols/esp_https_server.html>
- ESP-IDF flash encryption and NVS encryption: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/flash-encryption.html>
