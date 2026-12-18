# Exchange format: `pocket-brain-export/1`

> Loop 016 · Last reviewed: 2026-12-17
> How notes leave a Pocket Brain and come back: one manifest, two containers, and a fixed way to judge what a file holds. It is the contract between the reader's own portal page, the Pocket Hub, and any script.
> **Proposed** as decision D-047. Sections 1 to 6 are **Established**: built in the portal's page and in the reference tool, and both are held to the same example files on every `make test`. The Pocket Hub does not implement it yet.

Related: [web portal](web-portal.md) · [portal API](web-portal-api.md) · [data contract](web-portal-data.md) · reference tool: `tools/pbexchange/pbexchange.py` · example files: `test/fixtures/exchange/`.

## 1. What it is for

| Need | Answer |
|---|---|
| Take every note off the reader, to keep or to move | An **archive**: a ZIP file with the notes at their own paths, plus one list that vouches for them |
| The same in one text file | A **bundle**: that list, with each note's text inside it, as one JSON file |
| Put notes on the reader | Import an archive or a bundle, or **loose** `.md` and `.json` files |
| Look at Pocket Habit numbers in a spreadsheet | A **table** (CSV or JSON). It is a report: it cannot be imported back (section 7) |

The format carries notes and nothing else: no setting of the reader, no token, no certificate, no book, no kept version. A note is exported **byte for byte**, so a round trip gives back exactly the files that left.

```mermaid
flowchart LR
  subgraph reader["Reader"]
    card[("Notes on the card")]
    api["Portal API<br/>list · read · check · write"]
    card --- api
  end
  subgraph clients["Who reads and writes the format"]
    page["Portal page<br/>in the browser"]
    hub["Pocket Hub<br/>on the computer"]
    tool["pbexchange<br/>reference tool"]
  end
  file[["Archive (.zip)<br/>or bundle (.json)"]]
  api <-->|one note at a time| page
  api <-.->|same routes| hub
  page <-->|builds · judges| file
  hub <-.->|builds · judges| file
  tool <-->|builds · judges| file
```

The diagram shows the one rule that keeps the reader small: **the reader never sees an archive**. A client reads notes one by one and builds the file itself; to import, it opens the file itself and writes notes one by one through the checked write of the portal API. The dotted lines are the Pocket Hub's side, to be built by its own stream against this document.

## 2. The manifest

One JSON object, UTF-8, named `pocket-brain-export.json`.

```json
{
  "format": "pocket-brain-export/1",
  "exported_at": "2026-12-17T09:05:00-05:00",
  "generator": "pocket-brain-portal",
  "device": {"name": "Pocket Brain", "firmware": "0.7.0"},
  "scope": "all",
  "complete": true,
  "notes": [
    {"path": "Inbox/idea.md", "size": 25, "sha256": "702733d3…"},
    {"path": "Projects/plan.md", "size": 55, "sha256": "…"}
  ],
  "skipped": []
}
```

| Field | Required | Meaning |
|---|---|---|
| `format` | yes | Exactly `pocket-brain-export/1`. Anything else: the file is not read (`bad_manifest`) |
| `complete` | yes | `true` when every note of the scope is in the file. `false` when the writer left some out, whatever the reason |
| `notes` | yes | One entry a note: `path` (section 4), `size` in bytes (a whole number), `sha256` of the note's bytes, 64 lowercase hexadecimal characters. In a bundle, also `content` |
| `exported_at` | no | Local time of the export with its offset, ISO 8601 |
| `generator` | no | Who wrote the file: `pocket-brain-portal`, `pocket-hub`, `pbexchange`… |
| `device` | no | `name` and `firmware` of the reader the notes came from. Never a serial number or an address |
| `scope` | no | What was asked for: `all`, `notes` (everything except the notes under `Areas/Habits/`), one of the five folders, or `habits` (only the notes under `Areas/Habits/`). A reader of the file ignores a value it does not know |
| `skipped` | no | Notes left out: `path` and `reason` (`too_large`, `not_text`, `not_found`, `changed`, `read_error`, `not_listed`) |

A reader of the format ignores fields it does not know. A writer lists `notes` sorted by path, in code point order; a reader must not rely on it. A change of meaning makes `pocket-brain-export/2`; a reader of version 1 refuses it.

## 3. The two containers

### Archive: a ZIP file

- `pocket-brain-export.json` at the root, and each note at its own path (`Projects/plan.md`), nothing else.
- Entries are **stored** or **deflated**. Names are UTF-8.
- Not supported, by design: encryption, ZIP64, archives in several parts, any other compression. A reader of the format refuses them; nothing here needs them (a note is at most 262,144 bytes, a reader lists 4,000 notes).
- An archive opens in any ordinary ZIP tool, which is half its purpose: the notes are readable without Pocket Brain.

### Bundle: one JSON file

The manifest itself, with a `content` string in each note entry. `size` and `sha256` describe the UTF-8 bytes of `content`. Useful where a single text file travels better than a ZIP.

### Telling them apart

| The file… | is read as |
|---|---|
| starts with the bytes `PK` | a ZIP archive |
| starts with `{` (after white space) | a JSON bundle |
| anything else | not an archive (`not_an_archive`) |

When a person picks files to import, a `.json` file is taken as a bundle only if it is a JSON object whose `format` starts with `pocket-brain-export/`; any other `.json` file is a loose JSON note.

### A ZIP with no manifest

A plain ZIP of a notebook folder is accepted: every file whose name ends in `.md` or `.json` is judged as a note, the rest is ignored. **Nothing vouches for such notes**, and a client says so before importing them.

## 4. Paths

A path is the note's place on the card and its name in the archive. The rule is the reader's own (`pb::validate_note_path`):

| Rule | Limit |
|---|---|
| Relative, `/` between names, no `\` | |
| Starts with `Inbox`, `Projects`, `Areas`, `Resources` or `Archives`, then at least one name | |
| Ends in `.md` or `.json`, in lower case | |
| No empty name, no `.` or `..`, no name starting with a dot | |
| No character below U+0020, no U+007F, none of `< > : " \| ? *` | |
| No name ending with a dot or a space | |
| Length | 240 bytes in all, 64 bytes a name, 6 levels |

Two paths that differ only by ASCII capitals are **the same file** on the reader's card, so an archive that holds both is refused for the second (`duplicate_path`).

`test/fixtures/exchange/paths.json` lists 37 paths with the answer for each. The reader's C++ rule, the reference tool and the page are all tested against that one table.

## 5. Judging a file

A reader of the format first decides whether the file can be read at all, then gives **one verdict a note**. Only notes whose verdict is `ok` may be offered for import.

### The file as a whole

| Verdict | When |
|---|---|
| `ok` | |
| `not_an_archive` | neither container; or a ZIP whose directory is missing, cut or damaged |
| `unsupported_archive` | ZIP64, or a ZIP in several parts |
| `bad_manifest` | the manifest is not JSON, is not version 1, lacks `complete` or `notes`, has a malformed note entry, is larger than 2 MiB, or is there twice |
| `too_many_entries` | more than 10,000 files in the ZIP, or more than 4,000 notes |

### Each note

Checked in this order; the first that fails is the verdict.

| Verdict | When |
|---|---|
| `bad_path` | the path breaks a rule of section 4 |
| `duplicate_path` | the path, capitals aside, was already seen; or the ZIP holds two files of that name |
| `missing` | listed in the manifest and not in the container |
| `unsupported` | the ZIP entry is encrypted or uses another compression than stored or deflate |
| `too_large` | larger than 262,144 bytes, by its declared size or as soon as unpacking passes that size |
| `damaged` | the ZIP entry is cut, does not unpack, or does not match its own size or CRC-32 |
| `not_text` | the bytes are not UTF-8 |
| `size_mismatch` | not the size the manifest gives |
| `hash_mismatch` | not the SHA-256 the manifest gives |
| `ok` | with its `size` and `sha256` |

Files in a ZIP that the manifest does not list are **ignored**, never imported; a client shows how many.

A reader must stop unpacking an entry as soon as it passes the size limit, whatever size the ZIP declares: `too-large.zip` holds 8 MiB of line ends in 8 KiB, declared as 10 bytes.

### The example files

`test/fixtures/exchange/` holds 22 small files and `expected.json`, the verdicts for each. They are the contract in executable form: an implementation is right when it reaches every verdict.

| File | Shows |
|---|---|
| `good-stored.zip`, `good-deflated.zip`, `good-bundle.json` | the same five notes in the three shapes a writer may choose, among them a name with an accent, a JSON note and a Pocket Habit day note |
| `plain.zip` | no manifest: notes judged alone, a path outside the notebook refused, other files ignored |
| `bad-hash.zip`, `bad-size.zip`, `missing.zip`, `unlisted.zip` | the manifest and the content disagree |
| `bad-paths.zip`, `duplicate.zip` | paths that leave the notebook, that the card cannot hold, or that collide |
| `unsupported.zip`, `damaged.zip`, `too-large.zip`, `not-text.zip` | entries a reader must refuse, among them a decompression bomb |
| `bad-manifest.zip`, `bad-manifest-notes.zip`, `bad-bundle-format.json` | another version, a malformed list |
| `not-an-archive.zip`, `cut.zip`, `zip64.zip`, `plain-text.md` | not an archive of this format |
| `bad-bundle.json` | a bundle with the same faults a ZIP can have |

They are written by `tools/pbexchange/make_fixtures.py`, byte for byte the same on every run (a test checks it). Every note in them is invented.

## 6. Importing

Judging a file (section 5) says what the file holds. **What then happens to the reader is the client's and the reader's business, and the rules are the same for every client** (decision D-048):

```mermaid
sequenceDiagram
  participant P as Person
  participant C as Client (page or Hub)
  participant R as Reader
  P->>C: chooses a file
  C->>C: judges it (section 5)
  loop each note judged ok
    C->>R: import/check (writes nothing)
    R-->>C: accepted or not · new, same, or differs · current revision
  end
  C->>P: preview: new · already there · would replace · refused
  P->>C: ticks what may be replaced, confirms
  loop each note to write
    C->>R: notes/write, with the revision seen in the preview
    R-->>C: written (the replaced version kept first) or 409 if it changed since
  end
  C->>P: what was created, replaced, left alone, refused
```

The sequence shows that the card cannot change before the person has seen the list: the first loop only asks, the second only writes what was confirmed.

| Rule | Detail |
|---|---|
| Preview first | Every note is checked by the reader (`import/check`) before anything is written. The preview shows, for each: **new**, **already there** (same bytes: nothing to do), **would replace**, or **refused** with the reason |
| New notes | Ticked by default |
| A note that would replace another | **Not ticked** by default. One tick a note, or one action for all of them |
| Pocket Habit notes (`Areas/Habits/…`) | Left out unless the person asks for them with their own tick: they change the history the reader shows, and its habit list |
| Never a blind overwrite | A replacement carries the revision the preview saw. If the note changed since, the reader answers `409` and the note is **left alone** and reported |
| Never a loss | The reader copies the replaced version to `.pocketbrain/history/` before it writes; if that copy fails, nothing changes |
| The reader has the last word | A note the format accepts can still be refused by the reader: larger than 65,536 bytes, a control character, a Pocket Habit note that is not the kind its name says |
| Loose files | The person chooses one of the five folders and an optional subfolder; the file keeps its own name. No name is ever changed silently: a name the card cannot hold is refused |
| Stopping | An import can be stopped between two notes. What was written stays written and is reported |

## 7. The Pocket Habit table

`pocket-brain-habits/1`: the history the reader computes (`habits/summary`), one line a day. **A report, not a backup**: the notes themselves are in the archive.

- **CSV**: UTF-8, lines ended by CR LF, a header line. Columns: `date`, `checkins`, `readiness`, one column a gauge (`recovery`, `energy`, `mood`, `comfort`, `calm`, `motivation`), `sleep_hours`, `pain_place`, `pain`, `priority`, `priority_kept`, `day_rating`, one column a tracked habit (its key), then `<key>_sessions` and `<key>_satisfying` for habits that had timed sessions in the period. An empty cell means nothing was noted; `0` means zero was noted. A text cell that would start a formula in a spreadsheet (`=`, `+`, `-`, `@`) gets a leading `'`.
- **JSON**: `{"format": "pocket-brain-habits/1", "exported_at", "from", "to", "habits", "gauges", "days"}`, the fields of `habits/summary` ([portal API](web-portal-api.md)).

## 8. The reference tool

`tools/pbexchange/pbexchange.py`: Python, standard library only, no network, never talks to a reader.

```
pbexchange.py check   <file>               the verdicts as JSON; exit 1 if anything is refused
pbexchange.py list    <file>               one line a note
pbexchange.py pack    <folder> -o out.zip  an archive (or out.json: a bundle) from a notebook folder
pbexchange.py unpack  <file> <folder>      writes the accepted notes; never overwrites a file
```

It is the second implementation the format needs to be a format: the page's code and this tool were written separately and must agree on all 22 example files. It also writes the same bytes as the page for the same notes, which a test checks for both containers.

## 9. For the Pocket Hub

What an implementation on the computer has to do to be compatible, and nothing more:

1. Read and write the manifest of section 2 and both containers of section 3.
2. Reach every verdict of `test/fixtures/exchange/expected.json`, and every answer of `paths.json`.
3. Import by the rules of section 6, through the portal routes `import/check` and `notes/write`.
4. Export by listing and reading through `notes/list` and `notes/read`, checking each note against the revision the reader gives.

Nothing in this stream changes `hub/`. The Hub may also offer what the reader's page cannot: a folder on the computer as a source or a target, a scheduled backup, a comparison of two exports.

## 10. Limits and what is not done

| | |
|---|---|
| Not a snapshot | An export reads notes one after the other. A note changed during the export is exported as it was when read; the file is consistent note by note, not as a whole |
| 4,000 notes | The reader lists at most 4,000 notes. Beyond that an export says `"complete": false` with reason `not_listed` |
| Kept versions are not exported | `.pocketbrain/history/` and `.pocketbrain/trash/` stay on the card; they are reachable one by one through the portal (`history/list`, `history/read`) |
| No signature | The manifest vouches against accidents, not against a person who rewrites both a note and its hash. The archive is the owner's own file |
| No merge | An import replaces a note or leaves it; it does not combine two versions |
| Not tested | No browser but Chromium; no phone; no real reader. Archives made by other tools were tested with Python's `zipfile` only |
