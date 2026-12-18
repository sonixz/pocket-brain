# Web portal: data contract for notes and Pocket Habit

> Loops 014 and 016 · Last reviewed: 2026-12-17
> What the portal reads and writes on the card, and what it refuses. The portal adds **no new format for a note**: a note is the same plain file whether the reader's screen, an agent or the portal wrote it. The checks of sections 2 to 6 are built in `lib/pb_portal` and tested on the host; **nothing here runs on the reader yet**.
> Claims are marked **Established**, **Decided** (confirmed by the owner on 2026-12-17, D-040 to D-045 in [DECISIONS.md](../DECISIONS.md); it may not be built yet), **Proposed** (D-046 to D-050, built on the host in Loop 016 and waiting for the owner), **Hypothesis** or **Unknown** where they are not plain descriptions of the tested code.

Overview: [web-portal.md](web-portal.md) · API: [web-portal-api.md](web-portal-api.md) · security: [web-portal-security.md](web-portal-security.md) · archives: [exchange-format.md](exchange-format.md) · Pocket Habit's notes in full: [pocket-habit.md](pocket-habit.md).

## 1. The card as the portal sees it

```
Inbox/  Projects/  Areas/  Resources/  Archives/     the notebook: the five PARA folders
Areas/Habits/                                        Pocket Habit's notes, inside the notebook
.pocketbrain/history/                                versions the portal replaced; outside the notebook
.pocketbrain/trash/                                  notes the portal removed; outside the notebook
```

Only the five folders are the notebook. Everything else on the card (books, the reader's own files, hidden folders) is invisible to the portal: it cannot be listed, read or written through it. **Established**: every path passes `pb::validate_note_path`, the same guard the agent door uses. The one exception is the portal's own two folders of kept versions, which its signed-in owner can list and read, and nothing else can (section 5).

## 2. Paths

A path is relative to the card and uses `/`. `validate_note_path` (`lib/pb_core`) accepts it when:

| Rule | Limit |
|---|---|
| First folder | `Inbox`, `Projects`, `Areas`, `Resources` or `Archives` |
| File type | ends in `.md` or `.json` |
| Length | 240 bytes in all, 64 bytes per name, 6 levels |
| No way out | not absolute, no `\`, no empty name, no `.` or `..` |
| Nothing hidden | no name starting with `.` |
| Portable on a FAT card | no control character, none of the characters FAT reserves, no name ending in a dot or a space |

A refusal names the rule in its message. The portal never repairs a path: an import with a bad name is refused and the person renames the file. **Established** `test_note_check`.

## 3. The revision of a note

The revision is the **SHA-256 of the note's bytes**, as 64 lowercase hexadecimal characters. Anyone can compute it with `sha256sum`. It replaces dates and version counters, which a FAT card and a reader without a reliable clock cannot be trusted for.

- `notes/read` returns it; `notes/write` takes it as `base_revision` and returns the new one.
- The reader stores no revision anywhere: it reads the note and hashes it when asked. **Established**: the e2e test compares the API's revision with `sha256sum` of the file.
- Cost on the reader: hashing 64 KB with the chip's SHA hardware. **Hypothesis**: negligible next to the TLS handshake; not measured.

## 4. What a note must be to be written

`check_note(path, content)` runs before every write and for every `import/check`. It never touches the card.

| Check | Refusal `code` |
|---|---|
| The path passes section 2 | `bad_path` |
| At most 65,536 bytes; at most 16,384 under `Areas/Habits/` | `too_large` |
| Well-formed UTF-8: no overlong form, no surrogate, nothing above U+10FFFF | `bad_utf8` |
| No control character except tab and line ends (so no NUL, no escape sequences) | `control_character` |
| `.md`: the front matter, if there is one, parses: closed by `---`, at most 4,096 bytes and 32 keys, lines of the form `key: value` or `key: [a, b]` | `bad_front_matter` |
| `.json`: a JSON object or array | `bad_json` |
| Under `Areas/Habits/`: section 6 | `bad_habit_path`, `bad_habit_note` |

Accepted with a remark (`warnings`), not refused:

- a `.md` note without front matter (its file name serves as its title in search);
- a note longer than 32 KB (search only reads the first 32 KB).

What is deliberately **not** checked: Markdown itself. Any text is valid Markdown; the portal does not reformat, normalise line ends or touch a byte of what it is given. What was sent is what is stored, which is what makes the revision meaningful. **Established** `test_note_check`, `test_service_notes`.

## 5. Conflicts and kept versions

The agent door can create notes and never overwrite one (D-032). The portal can replace, under three conditions.

```mermaid
---
title: A write through the portal (scope: PortalService::write_note, host-tested) · Last reviewed: 2026-12-17
---
flowchart TD
  w["notes/write: path, content, base_revision"] --> k{"check_note passes?"}
  k -- no --> r422["422 invalid_note, nothing written"]
  k -- yes --> same{"card already holds exactly these bytes?"}
  same -- yes --> ok0["200 unchanged, nothing written"]
  same -- no --> ex{"a note is at this path?"}
  ex -- no --> b0{"base_revision given?"}
  b0 -- yes --> c1["409 revision_mismatch"]
  b0 -- no --> create["create, never overwriting"] --> ok1["200 created"]
  ex -- yes --> b1{"base_revision is the note's revision?"}
  b1 -- no --> c2["409 exists or revision_mismatch"]
  b1 -- yes --> keep["copy the present version to .pocketbrain/history/"]
  keep -- failed --> e500["500, nothing changed"]
  keep -- done --> replace["replace the note"] --> ok2["200, previous_kept"]
```

Read it as three promises. A note is replaced only by someone who read the version they are replacing. The replaced version is copied aside first, and if that copy cannot be made the replace does not happen. Sending the same write twice is harmless.

- **Where the copy goes**: `.pocketbrain/history/<folders>/<name>.<first 12 characters of its revision>.<ext>`, for example `.pocketbrain/history/Projects/plan.191168be1a39.md`. The folder is hidden, so it is outside the notebook: no agent and no search can list or read it. It is plain files; a person can also recover one by putting the card in a computer. **Established** `test_service_notes`, e2e step 11.
- **Removing a note moves it there too** (D-049, **Proposed**): `notes/delete` copies the note to `.pocketbrain/trash/` under the same kind of name, reads the copy back, and only then removes the note; it needs the revision that was read, as a replace does. If the copy cannot be made or checked, the note stays. The search index forgets the note at once, so an agent no longer finds it. **Established** on the host: `test_service_delete_and_history`, fixture 08, e2e step 15.
- **The signed-in owner can list, read and restore them** (D-049): `history/list` and `history/read` are the only two routes that look under `.pocketbrain/`, each id is checked so that it names a kept version and nothing else, and no route writes there. Restoring is an ordinary write of the kept text to the note's path, which in turn keeps the version it replaces; the kept version stays. An agent's token opens neither route. **Established** fixture 08, e2e step 16, and in the browser test.
- **The portal never erases, so these two folders only grow.** Every replace and every removal adds one file. Emptying them is on purpose not a portal route yet ([API §9](web-portal-api.md#9-specified-not-built)); until the owner decides, a person does it with the card in a computer. The card keeps no date for a version, so a list by age is not possible without a new file on the card. **Open**.
- **On the reader, a replace is three steps**, not one: write `<name>.tmp`, remove the old file, rename (`HalNoteStore.cpp`). FAT has no atomic replace. If power fails after the remove, the note exists only as `<name>.tmp`; the copy in the history is intact either way. **Established** from the code. The firmware integration must run the existing `.tmp` recovery for a note before replacing it (**Proposed**, overview §4.3).
- **The search index** learns of each write through `NoteIndexer`. **Established** in the simulator, where an agent's search finds a note the portal just wrote (e2e step 13); the reader needs a small addition to `MemoryEngine` (**Proposed**).

### Who may write what

| Writer | Create | Replace |
|---|---|---|
| Reader's own screens | yes | the day note only (D-032) |
| Agent through MCP | yes, with write permission | never |
| Portal | yes | yes, for the revision that was read, keeping the replaced version; it may also remove a note, to the trash |

Two writers can still meet: an agent creates a note while the portal page shows an older list, or the Pocket Habit screen rewrites today's day note after the page read it. In both cases the portal's write is refused with `409` and the current revision, and the person decides. Nothing is merged automatically. **Established** for the portal's side.

## 6. Pocket Habit notes

Pocket Habit keeps everything as notes under `Areas/Habits/`; their fields are described in [pocket-habit.md](pocket-habit.md#the-notes). The portal accepts a note there only if it **is** one of the four kinds and its name says so:

| Kind (`kind` in the API) | Path | Must be |
|---|---|---|
| Day note (`habit-day`) | `Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-day.md` | `type: habit-day`, and it passes `check_day_note` (values, sessions and answers in range) |
| Check-in (`habit-checkin`) | `Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-<rest>.md`; the reader writes `<hhmm>`, then `-2` to `-4` | `type: checkin` with a valid `date` and `time` |
| Habit log (`habit-log`) | same folder; the reader writes `<hhmm>-log` | `type: habit-log` with a valid `date` and `time` |
| Configuration (`habit-config`) | `Areas/Habits/config/habits-<yyyy-mm-dd>-<hhmm>.md`, or with `-2` to `-4` | `type: habit-config`, and it passes `check_habits` |

The rules follow how the reader itself reads these notes (`build_history`):

- A name ending in `-day.md` must hold a day note. Any other dated name holds a check-in or a habit log, told apart by their `type`, as the reader does.
- The month folder agrees with the file name (`2026-12/2026-12-14-…`), else `bad_habit_path`.
- **The `date` inside the note is the date in its name**, else `bad_habit_note`. The trends read the date from the name; a note whose two dates disagree would count on a day its own text denies.
- **A configuration has the reader's own kind of name.** The reader takes the configuration whose name sorts last as the one in force. A file named `zzz.md` there would stay in force for ever, whatever the owner set later on the reader; so any other name is `bad_habit_path`.

The parsers are Pocket Habit's own (`parse_checkin`, `parse_day_note`, `parse_habit_log`, `parse_habit_config` in `lib/pb_memory`); the portal adds no second reading of the format. **Established** `test_note_check`, fixture 04.

What this allows, and it is the point: **correcting an entry typed wrong on the reader**. The owner opens the day note in the browser, changes `exercise: 30` to `exercise: 45`, saves; the note is checked, the old version is kept, and the Pocket Habit screen shows 45 the next time it opens. **Established** on the host (fixture 04, `test_service_notes`); **Decided** as a feature (D-043), although it makes the portal a second writer of a note D-032 gave to the screen alone.

Limits to know:

- A configuration dated in the future is accepted and stays in force until a later one exists: the check knows no clock. **Risk**, small: only the signed-in owner can write one.
- The check is on the note's own shape. It does not check a day note against the habit configuration in force: a value for a habit that is not tracked is kept in the file and ignored by the trends, as it is today.
- The parsers are tolerant: a damaged field is dropped, not refused (Pocket Habit's rule, so that old notes keep reading). So a note with one misspelt field passes the check and loses that field's value in the trends. This is why the page corrects a day through a form and not as free text (below).
- A clock or time zone wrong on the reader puts its own entries on the wrong day. The portal cannot fix the reader's clock; `GET session` returns the reader's local time, and the page warns when it differs from the browser's by more than five minutes, or is not set. **Established** in the API, in the page's logic test and in the browser test.

### Correcting a day through the form

**Proposed** as D-050; **Established** on the host (`test_service_habits`, fixture 07, e2e step 14, browser test).

```mermaid
---
title: Correcting a Pocket Habit day (scope: the page and three portal routes, host-tested) · Last reviewed: 2026-12-17
---
sequenceDiagram
  participant P as Page
  participant R as Reader (portal)
  participant C as Card
  P->>R: habits/day with the date
  R->>C: read the day's notes
  R-->>P: fields of the day note, its revision
  Note over P: the person changes fields in a form
  P->>R: habits/day/render with the date, the revision read and the fields
  R-->>P: the note as Pocket Habit's own writer makes it (nothing written)
  Note over P: the page shows what changes and the note's text
  P->>R: notes/write with that text and the revision read
  R->>C: keep the replaced version, then write
  R-->>P: 200, previous_kept
```

The page never writes a day note's text itself: it sends the fields, and `day_note_markdown`, the function the reader's own screen uses, writes the note. A value the habit cannot hold is refused before anything is shown. What the person approves is the exact text that is then saved, by the same checked write as any note, so a day note the reader rewrote in the meantime is not overwritten (`409`).

- Timed sessions, and a session still running, are **not** in the form: they are carried over unchanged from the note on the card. Correcting a session is an edit of the note as text.
- A check-in or a habit log noted by mistake is removed from its day (to the trash); its values then leave the averages. They are not edited through a form.
- A day with no day note can be given one. The form then writes a note with `source: device`, as the reader does: the writer has no other value, and the trends do not read that field. **Limit**: a day note made in the portal cannot be told from one made on the reader, except by its kept versions.
- The reader's Pocket Habit screen reads the card each time it opens, so it shows the corrected day the next time it opens. **Hypothesis** for the real reader, where no portal runs yet.

## 7. Export, backup and import

**Decided** (D-044) that it needs no route; **Proposed** in its details (D-047, D-048); **Established** on the host for the page and for the reference tool. The format is its own document, because the Pocket Hub must read and write the same files: **[exchange-format.md](exchange-format.md)**.

| Question | Answer |
|---|---|
| Who builds an archive | The client: the page in the browser, or the Hub on the computer. It lists the notes and reads them one by one. The reader never holds an archive |
| What an archive is | A ZIP (or one JSON file) holding the notes byte for byte at their own paths, and a manifest `pocket-brain-export.json` that lists each note with its size and SHA-256 |
| Without the manifest | Still a usable backup: unzip it onto a card. An archive without one is imported as "not vouched for" |
| An export that could not read everything | Says so: `complete` is false and `skipped` names each note and the reason. The page says it too, before the download |
| Import | The reverse, one note at a time: the client opens the archive, checks each note against the manifest, asks `import/check` for each, shows the person what would be created, replaced, left alone or refused, and writes only what they chose |
| A note that would replace one | Never ticked for the person. Ticked, it is written with the revision the preview saw: if the note changed on the reader since, it is left alone and reported. The replaced version is kept |
| Pocket Habit notes in an archive | Left out until the person asks for them with their own tick: they change the history the reader shows |
| Loose `.md` and `.json` files | Accepted too, into a folder the person chooses |
| The habit history as a table | CSV or JSON built by the client from `habits/summary`; a report, not something to import ([exchange-format.md §7](exchange-format.md#7-the-pocket-habit-table)) |

- Time for a full export on the reader is **Unknown**: with one request per note and a TLS handshake each, 1,000 notes would take several minutes at today's 0.45 s per call. Keeping the connection open, or session tickets, would change that; both are to be measured on the reader (overview §4.2). The page shows its progress and can be stopped; what it built so far is not offered as a complete export.
- Notes larger than 256 KB cannot be read through the portal and are reported as skipped; the card in a computer remains the way to copy them. Notes larger than 64 KB can be exported and cannot be imported.
- The browser holds the whole archive in memory while it builds or reads one. A full notebook (4,000 notes of 64 KB) would be 256 MB: **Risk** on a phone. The Hub has no such limit.

## 8. What the portal never does to the card

- It never erases. Removing a note moves it to `.pocketbrain/trash/`; replacing one keeps the replaced version.
- It never writes outside the five folders, except the copies it keeps under `.pocketbrain/history/` and `.pocketbrain/trash/`.
- It never changes or removes a kept version.
- It never changes a note it was not asked to write, and never changes the bytes of one it was.
- It never reads or writes the reader's settings, books, tokens or keys.
