# Web portal: security architecture

> Loop 014 · Last reviewed: 2026-12-17
> How the portal keeps the notes to their owner. The controls in sections 3 to 9 are built in `lib/pb_portal` and tested on the host; **none of this runs on the reader yet**.
> Each claim is marked **Established** (tested or read in the code, with its source), **Decided** (a design choice the owner confirmed on 2026-12-17, D-040 to D-045 in [DECISIONS.md](../DECISIONS.md); it may not be built yet), **Proposed** (waiting for the owner), **Hypothesis** (believed, not checked) or **Risk** (known and not removed).
> No independent security review was made. The tests are unit tests under ASan and UBSan, curl against the simulator and one headless browser; there was no fuzzing and no test on the reader.

Overview: [web-portal.md](web-portal.md) · API: [web-portal-api.md](web-portal-api.md) · data: [web-portal-data.md](web-portal-data.md) · the existing agent door: [security-tls-secrets.md](security-tls-secrets.md).

## 1. What is protected, and from whom

| Asset | Where | If it leaks or is misused |
|---|---|---|
| The notes | the card | personal content read or changed |
| The login code | the reader's screen, for 2 minutes | whoever sends it first gets the session |
| The session token | the browser's cookie store, or the program's memory; on the reader only its SHA-256, in RAM | full portal access until the session ends |
| The reader's TLS key | NVS, unchanged by the portal | impersonation of the reader |
| The battery | | a reader kept awake by the network |

| Who might try | What they can do | Answer |
|---|---|---|
| **A website open in the owner's browser** | make the browser send requests to the reader (forms, scripts, links, frames), try to read the answers, point a domain name at the reader's address (DNS rebinding) | §5, §6: refused before the session is looked at |
| **Another device on the same Wi-Fi, listening** | read traffic | HTTPS only |
| **Another device on the same Wi-Fi, in the middle** | answer in the reader's place on the first visit | §2: **Risk**, not removed for a browser |
| **A paired AI agent** | use its MCP token; with write permission, create notes with any content | §7, §8: its token opens nothing here; a note is never run as code |
| **A scanner on the network** | open connections, guess codes | §3, §9 |
| **Someone holding the unlocked reader** | everything the owner can | out of scope: the portal trusts the person who can open its screen |
| **Malware in the owner's browser or computer** | everything the owner's browser can | out of scope |

## 2. Trusting the reader: the certificate question

The reader makes its own key and self-signed certificate the first time its server screen opens (D-019 to D-021). An agent is given the certificate's pin in the pairing QR code and refuses any other (D-020). **A browser cannot be given a pin.** It will show its warning page for a self-signed certificate, and the owner must choose to continue. **Established**: this is how browsers treat any certificate no authority signed.

What that costs: on the visit where the owner clicks through, a device in the middle of the Wi-Fi could present its own certificate, relay everything, and see the code and the session. **Risk.** Nothing the page does can detect it, because the page itself would come from the impostor.

| Option | What the owner does | Protection against a device in the middle | Cost |
|---|---|---|---|
| **A. Self-signed, accept the warning** | clicks through once per browser | none on the first visit. **Hypothesis**: later visits are protected if the browser remembers that exact certificate and warns again when it changes; to check on the owner's browsers | one warning |
| **B. Plain HTTP** | nothing | none, ever; the code, the session and the notes are readable by any device on the network. Browsers also refuse `Secure` and `__Host-` cookies on it | **Rejected** |
| **C. Through the Desktop Hub** | uses the Hub on the computer; the Hub pairs once from the QR code and checks the pin on every connection | full, the same as for agents | computer only; depends on the Hub (Loop 013 and later) |
| **D. Install the reader's certificate** | exports the certificate once and adds it to the computer's or phone's trusted list | full, no warning | several steps per device; an expert's path |
| **E. A public certificate for a public name** | nothing | full | needs a domain, a certificate authority and a service on the internet that the reader depends on. **Rejected**: it breaks "no cloud" |

**Decided** by the owner on 2026-12-17 (D-041): **A as the baseline**, with the reader's screen showing the certificate's fingerprint so that a careful owner can compare it with what the browser shows; **C as the recommended path on a computer**; **D documented** for those who want no warning. The owner's home Wi-Fi is the stated place of use; the portal should say plainly on its screen that it is not meant for a public network.

Two smaller points, both **Hypothesis** until tried: the certificate names `pocketbrain.local`, so opening the reader by its IP address adds a name mismatch to the same warning; and not every phone resolves `.local` names, which is why the reader's screen should show the IP address too.

## 3. Signing in

| Control | Detail | Status |
|---|---|---|
| Nothing to remember | no password exists. A code is made when the owner opens the portal on the reader, so every session proves the person holds the reader | **Established** `auth.cpp` |
| The code | 8 base32 characters (40 random bits), shown on the screen and in a QR code | **Established**, same form as the pairing code (D-012) |
| Short life | 2 minutes; one use; 5 wrong tries withdraw it | **Established** `test_auth`, fixture 06 |
| Guessing | 5 tries in 2^40 per code. On top, an address that sends 5 wrong codes waits, 1 s doubling to 5 min (`AuthRateLimiter`, as D-022), with its own counter, separate from the agents' | **Established** `test_service_rate_limit` |
| Compared in constant time | | **Established** by reading `auth.cpp` |
| In a link | the QR code carries the code after `#`. A browser never sends that part to a server, so it cannot reach a log; the page removes it from the address bar as soon as it has read it | **Established** in headless Chromium (`portal_browser_probe.py`) |
| A refused request is not a try | requests stopped by the checks of §5 never reach the code | **Established** `test_service_guard_and_routing`, fixture 05 |

**Risk**: the code is on the screen for up to 2 minutes; someone who can see the screen and reach the network can use it first. The owner would then find the code refused, and can disconnect the portal on the reader.

## 4. The session

| Control | Detail | Status |
|---|---|---|
| Token | `pbs_` + 32 random bytes in base64url. The reader keeps only its SHA-256, in RAM, never in NVS: a restart ends every session | **Established** `auth.cpp` |
| In a browser | cookie `__Host-pb_session`, `Secure; HttpOnly; SameSite=Strict; Path=/`, no `Domain`, no lifetime (it goes when the browser closes). The token is never in a response body or in the page's reach | **Established**: unit test, curl e2e step 4, and in Chromium: cookie kept, flags as set, `document.cookie` empty |
| In a program | `Authorization: Bearer`, the token returned once at login | **Established** fixture 02 |
| One at a time | a new login ends the earlier session. Two browsers cannot be signed in together | **Established**; **Decided** as the rule (D-042) |
| Idle end | 15 minutes without a request. Asking for the status does not count, so a page left open cannot keep itself alive | **Established** `test_auth`, fixture 06; the value is **Decided** (D-042) |
| Absolute end | 8 hours | **Established**; value **Decided** (D-042) |
| Ends with the screen | leaving the portal on the reader, or "disconnect", ends the session at once | **Established** in the library and the simulator; the screen itself is not built |

## 5. Requests from other sites

A browser will happily send a request to the reader on behalf of any page. Five independent layers stand in the way; each alone stops the usual attack.

```mermaid
---
title: What a request passes before it reaches a note (scope: PortalService::handle, host-tested) · Last reviewed: 2026-12-17
---
flowchart TD
  r["Request to /portal/..."] --> h{"Host is one of the reader's names?"}
  h -- no --> e421["421 wrong_host"]
  h -- yes --> o{"Origin absent, or the reader itself?"}
  o -- no --> e403["403 forbidden_origin"]
  o -- yes --> s{"Sec-Fetch-Site absent, same-origin or none?"}
  s -- no --> p{"GET of the page itself?"}
  p -- no --> e403
  p -- yes --> page["the page: no data in it"]
  s -- yes --> j{"POST with a JSON body?"}
  j -- no --> e415["405 or 415"]
  j -- yes --> c{"Valid session, and CSRF token if it came by cookie?"}
  c -- no --> e401["401, or 403 bad_csrf"]
  c -- yes --> run["the route runs"]
```

Read from the top: a request is turned away at the first question it fails, and the session is the last thing looked at, not the first.

| Layer | Stops | Status |
|---|---|---|
| `SameSite=Strict` | the browser does not attach the cookie to any request another site starts | **Established** by the cookie's flags; enforced by the browser |
| `Origin` must be the reader | scripts and forms on other sites, which browsers label with their own origin | **Established** `test_guard`, curl e2e step 6 |
| `Sec-Fetch-Site` | the same, by a header pages cannot forge; also other ports of the same machine | **Established** `test_guard` |
| JSON only | a plain HTML form cannot send `application/json`; a script that tries triggers a permission request (CORS preflight) that the reader always refuses, since it never sends any CORS header | **Established** fixture 05 |
| CSRF token in `X-PB-CSRF` | anything that slipped through with the cookie still lacks a value only the portal's page was given | **Established** `test_service_session`, fixture 01 |

Seen in a real browser (**Established**, `portal_browser_probe.py`, headless Chromium 159, the owner signed in next door): a page on another site sent a JSON request, a plain-text request and a self-posting form. The reader answered `403` to all three (the JSON one at its preflight), the page could read nothing, and nothing was written.

A link on another site may open the page itself, on purpose: the page holds no data, cannot be framed, and gets no cookie on such a load. Every request the page then makes comes from the reader's own origin.

## 6. DNS rebinding

A hostile site can make its own domain name point at the reader's address; the browser then believes it is talking to that site while it talks to the reader. The request arrives with `Host: that-domain`. The portal answers `421` to any `Host` that is not one of the reader's own names with its port, before anything else. **Established**: `test_guard`, fixture 05, curl e2e step 6.

## 7. What the page may run, and what a note may do

A note can be written by an AI agent. Its text must never become code in the owner's browser.

| Control | Detail | Status |
|---|---|---|
| The page's policy | `default-src 'none'`; one script and one style, each allowed by the SHA-256 of its exact text; no `unsafe-inline`, no `unsafe-eval`; connections to the reader only; images only as `data:`; no base URL, no form target, no framing | **Established** `page_csp`, `page_from_html` |
| It holds in a browser | in Chromium the page's own script ran, a script added to the page afterwards did not, `eval` was refused, and the page could not be framed | **Established** `portal_browser_probe.py` |
| Notes are data | a note only ever leaves the reader as a JSON string, with `nosniff`. No route serves a file from the card with a type a browser would render or run | **Established** by the list of routes |
| No outside requests | the policy blocks images and anything else from other hosts, so a note cannot make the page call out (no tracking image, no leak through a URL) | **Established** by the policy |
| The page is not on the card | **Decided** (D-044, overview §5): an agent with write permission cannot replace it |
| Rule for the real page | show note text with `textContent`, or with a Markdown renderer that emits no raw HTML and no `javascript:` link. The policy is the second line, not the first | **Proposed**: the page is not written yet |

## 8. Two doors that do not open each other

| Fact | Status |
|---|---|
| The portal never consults the agents' token store. An agent token (`pbt_…`) sent to the portal is not a session: `401` | **Established** `test_isolation`, fixture 05, curl e2e step 13 |
| A portal session token (`pbs_…`) sent to `/mcp` is not an agent token: `401` | **Established**, same tests |
| `/mcp` still refuses every request that carries an `Origin`, the portal page's included. The page cannot call MCP | **Established**, same tests |
| Signing in to the portal creates no agent token and changes nothing in NVS | **Established** `test_isolation` |
| The portal can replace a note; the agent door cannot (D-032). The portal does it only for the owner in person, only for the revision that was read, and keeps the replaced version first | **Established** `test_service_notes`; that the portal may write Pocket Habit notes is **Decided** (D-043) |
| The kept versions live under `.pocketbrain/history/`, which neither door can list or read | **Established** `test_service_notes` |

## 9. Logs, limits and staying awake

| Control | Detail | Status |
|---|---|---|
| Logs | method, path and status only. Paths of notes travel in bodies and are never logged; codes, tokens and note text never reach a print statement | **Established**: `tools/check-log-secrets.sh` covers `lib/pb_portal`; curl e2e checks the simulator's log for tokens, the CSRF token and note paths |
| Bodies | at most 132,096 bytes, checked before parsing; notes at most 65,536 bytes | **Established** |
| One connection | the server's own limit; a slow client is cut by its timeouts | **Established** in the firmware today; the portal adds nothing |
| Idle stop | only a sign-in or a request of a valid session keeps the server up. Anonymous traffic does not | **Established** `test_service_session` (`IdleStop`), simulator e2e step 15; wiring in the firmware **Proposed** |

## 10. Risks that remain

1. **First visit in a browser** can be intercepted by a device in the middle (§2). Mitigated by the Hub path and by comparing fingerprints, not removed.
2. **The single connection** can be held by any device on the network, which blocks the owner for as long as the server's timeouts allow. The agent door has the same weakness today.
3. **A signed-in browser left unattended** gives access until 15 quiet minutes pass. The page should offer "sign out" in plain view.
4. **The code is visible** on the reader's screen while it lives.
5. **What a write can damage**: a wrong edit replaces a note. The replaced version is kept, but nothing yet restores it from the portal; a person must copy it back from the card.
6. **Real browsers other than Chromium**, the reader's own web server, its memory under a large write, and its behaviour when a browser opens a second connection are all **Unknown** until tried on the device.
7. **No outside review.** One author, one session; the design should be read by someone else before it ships.

## 11. Decisions this document proposes

Recorded as D-040 to D-045 in [DECISIONS.md](../DECISIONS.md). They were proposed in Loop 014 and **confirmed by the owner on 2026-12-17**, after its report; his answers are quoted there. The five questions he answered are listed in `loops/014-report.json`.
