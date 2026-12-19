# Web portal: API contract, version 1

> Loops 014 and 016 · Last reviewed: 2026-12-17
> The contract between the reader and whoever talks to its portal: the portal's own page in a browser, or a program such as the Desktop Hub. Implemented in `lib/pb_portal` and tested on the host; **not on the reader yet**.
> Everything in sections 1 to 8 is **Established**: built, covered by `test/host/test_portal.cpp`, and replayed from `test/fixtures/portal-api/`. Section 9 is specified and not built.

Overview and constraints: [web-portal.md](web-portal.md) · security: [web-portal-security.md](web-portal-security.md) · data: [web-portal-data.md](web-portal-data.md) · archives: [exchange-format.md](exchange-format.md).

## 1. Conventions

| Rule | Detail |
|---|---|
| Base | `https://<reader>:8765/portal`. HTTPS only, the same server and certificate as `/mcp`. The API name is `pocket-brain-portal/1`, under `/portal/api/v1/`. |
| Reading and acting | `GET` only for the page and the session status. Everything else is `POST` with `Content-Type: application/json` and a JSON object as the body, even when it only reads. |
| Why POST for reads | The reader logs the method, the path and the status of each request. A note's path in a URL would land in that log; in the body it does not. It also keeps every route out of reach of a plain link or image tag on another site. |
| Text | UTF-8. A note travels as a JSON string, so a note of N bytes makes a body of up to about 2 N bytes. |
| One at a time | The reader serves one connection at a time. A client sends its requests one after the other and waits for each answer. |
| Answers | JSON object, `Content-Type: application/json`, except the page. Every answer carries `Cache-Control: no-store`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer` and a `Content-Security-Policy`. |
| Errors | `{"error": "<code>", "message": "<one sentence for a person>"}` with the HTTP status that fits. Codes are stable; messages may change. |
| Unknown fields | A client ignores fields it does not know. The server ignores unknown request fields. New fields may appear within version 1; a change of meaning makes a version 2 under `/portal/api/v2/`. |

### Limits

Returned to a signed-in client by `GET session` as `limits`, so a client never has to hard-code them.

| Limit | Value | Field |
|---|---|---|
| Largest note the portal writes | 65,536 bytes | `note_bytes` |
| Largest Pocket Habit note | 16,384 bytes | `habit_note_bytes` |
| Largest note the portal reads | 262,144 bytes | `read_bytes` |
| Largest request body | 132,096 bytes | `body_bytes` |
| Largest page of a list | 1,000 notes (500 when not asked) | `list_page` |
| Kept versions listed in one answer | 1,000 | |
| Days in one Pocket Habit history | 90 | |
| Login code | 8 characters, 2 minutes, 5 tries | |
| Session | ends after 900 s without a request, and after 28,800 s whatever happens | `idle_timeout_s`, `max_session_s` at login |

### Checks made before any route

In this order; the first that fails answers. None of them looks at the session.

| Check | Failure |
|---|---|
| `Host` is one of the reader's own names, port included | `421` `wrong_host` |
| `Origin`, when present, is `https://` + that same `Host` | `403` `forbidden_origin` |
| `Sec-Fetch-Site`, when present, is `same-origin` or `none`. One exception: `GET /portal` also accepts other values, so that a link on another site can open the page | `403` `forbidden_origin` |
| The path is a known route | `404` `not_found` |
| The method fits the route | `405` `method_not_allowed`, with `Allow` |
| The body is at most `body_bytes` | `413` `too_large` |
| `Content-Type` is `application/json` (parameters such as `charset` are accepted) | `415` `unsupported_media_type` |
| The session is valid (every route except the page, the status and the login) | `401` `unauthorized` or `session_expired`, with `WWW-Authenticate: Bearer realm="pocket-brain-portal"`; `403` `bad_csrf` |

## 2. The page

`GET /portal` (also `/portal/`) answers the portal's page: one HTML file, `text/html; charset=utf-8`, possibly with `Content-Encoding: gzip`. Its policy allows one inline script and one inline style, each named by its SHA-256, connections to the reader only, and no framing. `503` `no_page` when the build carries no page.

The page is `lib/pb_portal/web/portal.html`. It uses nothing but the routes below, so anything it does a program can do too. A link may carry the sign-in code after a `#`, as in `https://<reader>:8765/portal#code=K7QF-2MXA`: a browser never sends that part to a server, and the page removes it from the address bar before it signs in.

## 3. Sessions

### `GET /portal/api/v1/session`

Who am I? Never fails for lack of a session, never extends one, and needs no CSRF token: it is how a reloaded page gets its token back.

Signed out:

```json
{"api": "pocket-brain-portal/1", "authenticated": false, "login_open": false}
```

`login_open` says whether the reader is showing a code right now.

Signed in:

```json
{
  "api": "pocket-brain-portal/1",
  "authenticated": true,
  "csrf": "<token>",
  "idle_left_s": 900,
  "expires_in_s": 28800,
  "device": {"name": "Pocket Brain", "firmware": "0.7.0", "time": "2026-12-17T09:05"},
  "limits": {"note_bytes": 65536, "habit_note_bytes": 16384, "read_bytes": 262144,
             "body_bytes": 132096, "list_page": 1000},
  "features": ["notes", "import", "habits", "history", "delete"]
}
```

`features` names the groups of routes this reader answers: `notes` and `import` (section 4), `habits` (section 5), `history` (section 6), and `delete` when the reader's storage can move a note to the trash. A client shows only what is listed; a reader that sends no `features` has `notes` and `import`.

`device.time` is the reader's local time to the minute, absent when its clock is not set. A page compares it with the browser's clock and warns when they disagree: a wrong clock or time zone on the reader puts Pocket Habit entries on the wrong day.

### `POST /portal/api/v1/session/login`

Request: `{"code": "K7QF-2MXA", "transport": "cookie"}`. Spaces and hyphens in the code are ignored and letters are folded to upper case. `transport` is `cookie` (the default, for a browser) or `bearer` (for a program).

With `cookie`, the answer sets `__Host-pb_session=<token>; Path=/; Secure; HttpOnly; SameSite=Strict` and its body holds no token:

```json
{"authenticated": true, "transport": "cookie", "csrf": "<token>", "idle_timeout_s": 900, "max_session_s": 28800}
```

With `bearer`, no cookie is set and the body also has `"token": "pbs_..."`, shown this once. The program then sends `Authorization: Bearer pbs_...` and needs no CSRF token.

A successful login **ends any earlier session**: there is one session at a time.

| Status | `error` | When |
|---|---|---|
| 400 | `bad_request` | no `code` string, or an unknown `transport` |
| 403 | `wrong_code` | with `attempts_left`; at 0 the code is withdrawn |
| 409 | `login_closed` | the reader shows no code |
| 410 | `code_expired` | the code is older than 2 minutes |
| 429 | `too_many_attempts` | with `Retry-After`; this address sent 5 wrong codes |

### `POST /portal/api/v1/session/logout`

Body `{}`. Ends the session; with a cookie session the answer also clears the cookie. `{"authenticated": false}`.

### How a request carries its session

| Client | Sends | CSRF |
|---|---|---|
| Browser | the cookie, automatically | `X-PB-CSRF: <token>` on every POST except login |
| Program | `Authorization: Bearer pbs_...` | not needed |

A request that has an `Authorization` header is judged on it alone, even if a cookie is present.

## 4. Notes

A path is relative to the card, starts with one of `Inbox`, `Projects`, `Areas`, `Resources`, `Archives`, and ends in `.md` or `.json`; the full rules are in the [data contract](web-portal-data.md#2-paths). A **revision** is the SHA-256 of a note's bytes, 64 lowercase hexadecimal characters.

### `POST /portal/api/v1/notes/list`

Request: `{"folder": "Projects", "limit": 500, "after": "Projects/plan.md"}`, all optional. `folder` is one of the five folders, or absent for all.

```json
{
  "total": 3,
  "truncated": false,
  "notes": [{"path": "Areas/garden.md", "size": 69}, {"path": "Inbox/idea.md", "size": 25}],
  "next": "Inbox/idea.md"
}
```

Notes are sorted by path. `next` is the last path of this page when there are more, else `null`; send it back as `after`. `total` counts every note of the folder. `truncated` is true when the card holds more notes than the reader lists in one go (4,000). Files that are not notes (other types, hidden or temporary files) are not listed. `400` `bad_folder`, `bad_request`.

### `POST /portal/api/v1/notes/read`

Request: `{"path": "Projects/plan.md"}`.

```json
{"path": "Projects/plan.md", "size": 24, "revision": "191168be…f13ee8ed", "writable": true, "content": "# Plan\nShip the portal.\n"}
```

`writable` is false when the note is larger than `note_bytes`: it can be read, not saved back.

| Status | `error` | When |
|---|---|---|
| 400 | `bad_path` | the path breaks the rules, with the reason |
| 404 | `not_found` | |
| 413 | `too_large` | larger than `read_bytes` |
| 422 | `not_text` | the file is not UTF-8 |

### `POST /portal/api/v1/notes/write`

Request: `{"path": "...", "content": "...", "base_revision": "<revision>"}`. Leave `base_revision` out (or `null`) to **create**; give the revision that was read to **replace**.

```json
{"path": "Projects/plan.md", "size": 38, "revision": "…", "kind": "markdown",
 "created": false, "unchanged": false, "previous_kept": true}
```

`kind` is `markdown`, `json`, `habit-checkin`, `habit-day`, `habit-log` or `habit-config`. `previous_kept` says the replaced version was first copied to the history folder.

The rules, in order:

1. The note is checked ([data contract §4](web-portal-data.md#4-what-a-note-must-be-to-be-written)). A refusal is `422` `invalid_note` with a `code` and writes nothing.
2. If the card already holds **exactly these bytes** at that path, the answer is `200` with `"unchanged": true` and nothing is written, whatever `base_revision` says. A client that lost an answer can therefore send the same request again safely.
3. Creating where a note exists: `409` `exists`.
4. Replacing a note whose revision is not `base_revision`, or that is gone: `409` `revision_mismatch`. Both 409 answers carry `current_revision` (`null` when the note is gone).
5. Otherwise the note is written. Before a replace, the replaced version is kept; if that copy fails, nothing changes and the answer is `500` `storage_error`.

Other failures: `400` `bad_request`; `413` `too_large` when the note on the card is too large to read (it is left alone); `500` `storage_error`.

### `POST /portal/api/v1/import/check`

Same body as a write, without `base_revision`. Always `200`, and **never writes**:

```json
{"ok": true, "kind": "markdown", "warnings": ["no front matter: the file name is used as the title"],
 "revision": "…", "exists": true, "same": false, "current_revision": "…"}
```

When `ok` is false, `code` and `message` say why. `exists`, `same` and `current_revision` describe what a write would meet on the card; they are given only for a path that passes the rules. An import is then: check every file, show the person what will be created, replaced or skipped, and write one note at a time. The files an import and an export exchange are described in [exchange-format.md](exchange-format.md).

### `POST /portal/api/v1/notes/delete`

Request: `{"path": "Projects/plan.md", "base_revision": "<revision>"}`. Both are required: a note is removed only as the version that was read.

```json
{"path": "Projects/plan.md", "deleted": true, "already": false, "kept_as": "deleted/Projects/plan.371d41884777.md"}
```

The note is **moved to the trash**, never erased: its bytes are first copied to `.pocketbrain/trash/` and compared, and only then is the note removed from the notebook. `kept_as` is the id of that copy for `history/read`. Sent again after a lost answer, the same request answers `200` with `"already": true`.

| Status | `error` | When |
|---|---|---|
| 400 | `bad_request`, `bad_path` | no `base_revision`, or a path that breaks the rules (a kept version cannot be removed) |
| 404 | `not_found` | no note at this path, and no copy of that revision in the trash |
| 409 | `revision_mismatch` | the note is not the version named, with `current_revision` |
| 413 | `too_large` | the note is too large to read; it is left alone |
| 500 | `storage_error` | the copy could not be made or checked; the note is still there |
| 501 | `not_supported` | this reader's storage cannot remove a note (`delete` is not in `features`) |

## 5. Pocket Habit

Three routes that read. They compute with the reader's own Pocket Habit code (`pb_memory`), the same that draws its screens and answers agents, so the page shows the numbers the reader shows. **None of them writes**: a correction is saved by `notes/write`, under its usual rules.

Dates are the reader's local days, `YYYY-MM-DD`.

### `POST /portal/api/v1/habits/summary`

Request: `{"days": 30, "until": "2026-12-17"}`, both optional. `days` is 1 to 90 (30 when absent); `until` is the last day (today when absent). `400` `bad_request` outside these; `409` `clock_not_set` when the reader does not know the date and the request gives no `until`.

```json
{
  "from": "2026-12-15", "to": "2026-12-17",
  "habits": [{"key": "exercise", "label": "Exercise", "unit": "minutes", "kind": "good", "step": 5}],
  "gauges": ["recovery", "energy", "mood", "comfort", "calm", "motivation"],
  "days": [
    {"date": "2026-12-15", "checkins": 0, "sessions": {}, "habits": {"reading": 20}},
    {"date": "2026-12-16", "checkins": 1, "energy": 7, "calm": 7, "readiness": 62, "sleep_hours": 7,
     "day_rating": 6, "sessions": {}, "habits": {"exercise": 30, "alcohol": 7}},
    {"date": "2026-12-17", "checkins": 0, "sessions": {}, "habits": {}}
  ],
  "notes_read": 3
}
```

One row a day, oldest first, with a row for every day of the range. **A field that is absent was not noted that day; a `0` is a zero that was noted.** A client draws them differently.

| Field of a day | Meaning |
|---|---|
| `checkins` | check-ins that day |
| one per gauge (`energy`, …) | the day's average of that gauge, 1 to 10, one decimal |
| `readiness` | 0 to 100, as the reader computes it |
| `sleep_hours` | 5 to 9, where 5 stands for under 6 hours and 9 for 9 or more |
| `pain_place`, `pain` | `none`, `head`, `back`, `neck`, `joints`, `other`; 0 to 10 |
| `priority`, `priority_kept` | a habit key or `none`; 0 no, 1 partly, 2 yes |
| `day_rating` | 1 to 10 |
| `habits` | value by habit key, in the habit's `unit`: `minutes`, `count` or `yes/no` |
| `sessions` | by habit key, `{count, satisfying}` for timed sessions |

`habits` at the top is the habit list in force (the reader's own, or the one in `Areas/Habits/habits.json`); `kind` is `good` or `bad`.

### `POST /portal/api/v1/habits/day`

Request: `{"date": "2026-12-16"}`.

```json
{
  "date": "2026-12-16",
  "path": "Areas/Habits/2026-12/2026-12-16-day.md",
  "habits": [],
  "day_note": {"revision": "819cf5f1…aa991b17", "readable": true,
               "fields": {"time": "21:04", "values": {"exercise": 30, "alcohol": 7}, "sleep_hours": 7,
                          "pain_place": null, "pain": null, "priority": "", "kept": null, "day": 6,
                          "evening": false, "sessions": [], "running": false}},
  "entries": [
    {"path": "Areas/Habits/2026-12/2026-12-16-0705.md", "size": 201, "kind": "habit-checkin", "ok": true,
     "time": "07:05", "revision": "758a8da8…ab1910f0", "values": {"energy": 7, "recovery": 6}},
    {"path": "Areas/Habits/2026-12/2026-12-16-day.md", "size": 175, "kind": "habit-day", "ok": true,
     "time": "21:04", "revision": "819cf5f1…aa991b17"}
  ]
}
```

`path` is where that day's note is, or would be. `day_note` is `null` when the day has none; `readable` is false, without `fields`, when the file is there and is not a day note the reader can read (it can then be edited as text only). `entries` lists every Pocket Habit note of that day in the order of their paths; one that does not pass its check has `"ok": false` and a `message`.

### `POST /portal/api/v1/habits/day/render`

Turns the fields of a correction into the day note **as the reader's own writer makes it**, and writes nothing.

Request: `{"date": "2026-12-16", "base_revision": "<revision of the day note, or null when there is none>", "fields": {...}}`, with `fields` as in `habits/day`: `values`, `sleep_hours`, `pain_place`, `pain`, `priority`, `kept`, `day`, `evening`. A field left out or `null` is a field not noted. Timed sessions and a running session cannot be sent: they are carried over from the note on the card.

```json
{"path": "Areas/Habits/2026-12/2026-12-16-day.md", "kind": "habit-day", "content": "---\ntitle: Day 2026-12-16\n…",
 "size": 214, "revision": "…", "exists": true, "same": false}
```

The client shows `content` to the person and, when they agree, sends it unchanged to `notes/write` with the same `base_revision`. `same` says the correction changes nothing.

| Status | `error` | When |
|---|---|---|
| 400 | `bad_request` | no `date` or `fields`, or a field of the wrong type |
| 409 | `revision_mismatch` | the day note is not the version named, with `current_revision` |
| 413 | `too_large` | the day note on the card is too large; it is left alone |
| 422 | `invalid_note` with `code` `bad_habit_note` | a value the habit cannot hold (minutes above 1,440, a count above 99, an unknown habit or place), or a day note on the card that cannot be read as one |

## 6. Kept versions

Every version the portal replaces is kept under `.pocketbrain/history/`, and every note it removes under `.pocketbrain/trash/` ([data contract §5](web-portal-data.md#5-conflicts-and-kept-versions)). Two routes read them. Nothing in the portal erases one, and there is no route to write there.

An **id** is `replaced/` or `deleted/`, then the note's path with the first 12 characters of its revision before the extension: `replaced/Projects/plan.191168be1a39.md`.

### `POST /portal/api/v1/history/list`

Request: `{"path": "Projects/plan.md"}` for the versions of one note, or `{}` for all.

```json
{"total": 2, "truncated": false, "versions": [
  {"id": "deleted/Projects/plan.371d41884777.md", "origin": "deleted", "path": "Projects/plan.md",
   "revision_prefix": "371d41884777", "size": 35},
  {"id": "replaced/Projects/plan.191168be1a39.md", "origin": "replaced", "path": "Projects/plan.md",
   "revision_prefix": "191168be1a39", "size": 24}
]}
```

Sorted by id. At most 1,000 versions are listed; `truncated` says there are more, and a `path` narrows the list. The card keeps no date for a version, so the list has none. `400` `bad_path`.

### `POST /portal/api/v1/history/read`

Request: `{"id": "replaced/Projects/plan.191168be1a39.md"}`.

```json
{"id": "replaced/Projects/plan.191168be1a39.md", "origin": "replaced", "path": "Projects/plan.md",
 "size": 24, "revision": "191168be…f13ee8ed", "intact": true, "content": "# Plan\nShip the portal.\n"}
```

`intact` is true when the bytes still have the revision the id names. **Restoring** is an ordinary `notes/write` of `content` to `path`: a create when the note is gone, a replace with the current revision otherwise, which in turn keeps the version it replaces. The kept version stays.

`400` `bad_id` (not an id of this form; `..` and other folders are refused), `404` `not_found`, `413` `too_large`, `422` `not_text`.

## 7. Error codes

| `error` | Status | Meaning |
|---|---|---|
| `wrong_host` | 421 | the request names the reader by a name that is not its own |
| `forbidden_origin` | 403 | the request comes from another site |
| `not_found` | 404 | unknown route, or no note at this path |
| `method_not_allowed` | 405 | |
| `too_large` | 413 | body, or note |
| `unsupported_media_type` | 415 | the body is not declared as JSON |
| `unauthorized` | 401 | no session |
| `session_expired` | 401 | the session ended on its own |
| `bad_csrf` | 403 | cookie session without the right `X-PB-CSRF` |
| `bad_request` | 400 | the body is not the JSON object the route expects |
| `login_closed`, `code_expired`, `wrong_code`, `too_many_attempts` | 409, 410, 403, 429 | login |
| `bad_folder`, `bad_path`, `bad_id` | 400 | |
| `clock_not_set` | 409 | the reader does not know the date |
| `not_supported` | 501 | this reader cannot do it; see `features` |
| `not_text` | 422 | the file read is not UTF-8 |
| `invalid_note` | 422 | with `code`: `bad_path`, `too_large`, `bad_utf8`, `control_character`, `bad_front_matter`, `bad_json`, `bad_habit_path`, `bad_habit_note` |
| `exists`, `revision_mismatch` | 409 | with `current_revision` |
| `storage_error` | 500 | the card refused |
| `internal_error` | 500 | a fault in the reader's own code; not expected, report it |
| `no_page` | 503 | |
| (none) | 431 | answered by the web server itself, before the portal, when the request's headers exceed its limit; the body is the server's own text, not this JSON shape |

## 8. The shared fixtures

`test/fixtures/portal-api/*.json` holds the contract as exchanges, with no token in them. The C++ test replays every exchange against the real service on each `make test`; a client in another language can replay the same files against its own stub of the reader.

| File | Shows |
|---|---|
| `01-browser-session.json` | code, cookie, CSRF token, status, logout |
| `02-program-session.json` | bearer login, one session at a time |
| `03-notes.json` | list by pages, read, create, replace, conflicts, repeat after a lost answer |
| `04-import-and-habits.json` | import check, Pocket Habit kinds, correcting a day note |
| `05-guard.json` | Host, Origin, Sec-Fetch-Site, content type, methods, an agent token refused |
| `06-expiry.json` | code and session expiry, five wrong codes, disconnect on the reader |
| `07-habits.json` | the history, a day, a correction rendered then saved, a value out of range, a stale correction |
| `08-delete-and-history.json` | `features`, remove to the trash, a repeated remove, kept versions listed and read, restore |

Format (`pocket-brain-portal-fixture/1`): `card` is the notes on the card at the start; each step has an optional `device` list (what the owner does on the reader first: `open_login`, `close_login`, `end_session`, `wait_s:<seconds>`), a `request` (`method`, `path`, `headers`, `body`) and the expected `response` (`status`, and optionally `headers` and `body`).

- In a request, `{{name}}` stands for a value learned earlier, also inside a body's text. `{{code}}` is the code the reader shows after `open_login`.
- In a response, `{{name}}` stands for any non-empty text, remembered under that name; if the name is already known the text must be the same. `{{any}}` matches without remembering.
- A response `body` lists the fields that must be there with these values; the answer may have more. `"$absent": ["token"]` lists fields that must not be there. A header given as `null` must be absent.
- The fixture reader's names are `pocketbrain.local:8765` and `192.168.1.20:8765`, its firmware is `0.0.0-test`, and its clock says `2026-12-17T09:05`.

## 9. Specified, not built

**Proposed**; each needs its own tests before it exists.

| Route | Purpose | Notes |
|---|---|---|
| `POST habits/config` | read the habit list in force | `habits/summary` and `habits/day` already carry it. Writing a new configuration is a `notes/write` of a `habit-config` note |
| `POST notes/search` | the same lexical search agents use | Needs the `MemoryEngine`, which the portal does not hold today |
| `POST notes/move` | rename, or move between the five folders | Today: write the note at its new path, then remove the old one |
| `GET info` | storage used and free, note count | Needs a card query |
| Emptying the trash, dropping kept versions | free space on the card | On purpose not in the portal: it would be its only way to erase. Until decided, a person does it with the card in a computer |

**Export and backup need no route.** A client lists the notes and reads them one by one, then builds the archive itself: the page in the browser, or the Hub on the computer. The reader never holds an archive in memory. **Import needs none either**: the client opens the archive, checks it, and sends one `import/check` then one `notes/write` a note. The archive both sides read and write is [exchange-format.md](exchange-format.md).
