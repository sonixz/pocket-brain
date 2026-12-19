# The Pocket Habit engine · a profile the reader can interpret on its own (Loop 026)

What Pocket Habit can be configured to do today, what a configurable engine needs, and how a profile travels from Pocket Hub to the reader. An architecture document with a prototype on a computer: **no firmware reads a profile**, and nothing here was run on a reader.

Related: the reader's MCP server and its contract are in [reader-mcp.md](reader-mcp.md) · the meaning of goals, modes, budgets and counts is Loop 028's `docs/pocket-habit-presets.md` · the format's contract is [`contracts/pocket-habit-profile/1/`](../contracts/pocket-habit-profile/1/README.md) · what the Hub's screens need is [hub-reader-interface-needs.md](hub-reader-interface-needs.md).

## How to read the status of a fact

| Status | Meaning |
|---|---|
| **Measured on a reader** | Seen on the owner's X4 Pro, with the firmware version and the date. |
| **Established on a computer** | The reader's own code, or this loop's prototype, run in the host tests of this repository. |
| **Read in the code** | Read in the firmware's sources; no test of this loop runs it. |
| **Never run** | Built, and never executed on a reader. Everything new in RC6 is in this state. |
| **Proposed** | A design of this loop. Not built into any firmware, not approved by the owner. |

## 1. The answer in one page

1. **Today, one thing is configurable: the list of habits.** RC5 (on the owner's reader) and RC6 (built, never run) track 1 to 12 habits that an agent paired with `habits` and `write` can replace with `pb_habit_setup`. The six gauges, the routines, the readiness score and the Trends page are fixed in the code. No goal, limit, mode or time budget exists in any firmware.
2. **A profile is one JSON file of at most 8,192 bytes**, format `pocket-habit-profile/1`: the habits, up to six goals and limits, three modes and their budgets. Its identity is the SHA-256 of its bytes. *Proposed (D-093).*
3. **It would live on the card as a write-once file named by the minute it was installed**, `Areas/Habits/profiles/profile-2027-06-14-0900.json`. The newest file the reader accepts is in use; the date in its name is its first day in use; a refused file changes nothing. *Proposed (D-094).* The reader already stores its habit list this way.
4. **The reader interprets it alone.** Every number comes from the profile and the notes on the card: no network, no Hub, no agent, and nothing derived is stored. *Established on a computer* with the prototype and the reader's own history code; in no firmware.
5. **The reader is the judge of a profile.** The Hub checks with the same examples and must reach the same verdicts. *Proposed (D-095).*
6. **A profile cannot reach a reader over the network today.** MCP has no tool for it and the web portal refuses a `.json` file under `Areas/Habits/`. Only the habit list can travel. *Established on a computer.*
7. **Sync comes in stages** (*proposed*, D-096): today, read-only, the Hub can compute a profile's counts itself from `pb_habit_summary`; later, a firmware with two read-only tools (the profile in use, a check of a candidate); last, an install that the owner approves on the reader's screen, each time.
8. **The RC6 image is unchanged** by this loop: the prototype is a host library that the firmware build does not copy (D-097).

## 2. What RC6 really has

| Subject | RC5, 0.6.0 (on the reader) and RC6, 0.7.0 (built) | Configurable? | Status and source |
|---|---|---|---|
| The habits tracked | 1 to 12; each a key, a label (32 bytes), a unit (`minutes`, `count`, `yes/no`), a kind (`good`, `bad`) and a step | **Yes**: the newest valid note `Areas/Habits/config/habits-<date>-<hhmm>.md`, else eleven defaults | Established on a computer (`lib/pb_memory/src/habits.cpp`, `test_memory`); the tool measured on a reader with RC5 on 2026-12-17 |
| Changing that list from outside | `pb_habit_setup`, needs `habits` and `write`; writes a new note, never edits one | — | Established on a computer (fixture 05 of the MCP contract, `test_profile`) |
| The six gauges of the check-in | energy, recovery, mood, comfort, calm, motivation, 1 to 10 | No | Read in the code (`kGaugeKeys`) |
| The readiness score | from the day's gauge means, at least three of them | No | Established on a computer (`test_memory`) |
| The morning and evening routines | their questions and their order | No | Read in the code (`lib/pb_ui`) |
| What a day holds | check-ins, one day note (the only note the reader rewrites), logs added by agents, timed sessions | No | Established on a computer |
| History | up to 90 days, built from the notes each time it is asked | No | Read in the code (`kMaxHistoryDays`, `build_history`) |
| Goals, limits, modes, time budget, consistency | **none** | — | Read in the code: no such word in `lib/` before this loop |
| A file under `Areas/Habits/profiles/` | never opened by the firmware; not indexed (only `.md` is); readable with `pb_read_note` by a token with `habits` | — | Established on a computer (fixture 04 of the MCP contract) |
| Writing a `.json` file under `Areas/Habits/` over the network | impossible: no MCP tool writes there, and the portal answers `bad_habit_path` | — | Established on a computer (`lib/pb_portal/src/note_check.cpp`) |

So « configurable Pocket Habit » on today's firmware means the habit list and nothing else. Everything below the first two rows needs firmware work that this loop designs and does not do.

## 3. The profile

One file, strict, small. The fields, their limits, the fifteen codes a judge gives and 85 examples are in the [contract](../contracts/pocket-habit-profile/1/README.md). In short:

| Part | Holds |
|---|---|
| `habits` | the list of the Today page, exactly what `pb_habit_setup` takes |
| `weekend_days`, `modes` | which days are weekend days, and for weekday, weekend and camping a time budget and a routine (`full` or `short`) |
| `goals` | on a habit or on a signal (the check-in, the priority kept, the hours slept); counted in days a week or as a weekly total; an amount per mode, a mode left out pauses the goal |
| `limits` | on a habit to watch; an amount per mode not to exceed, and days a week |
| `x` | free, for the tool that made the profile; the reader ignores it |

**Two kinds of version.** The format has one: `pocket-habit-profile/1`. A judge refuses any other, so a format 2 gets its own contract folder and a reader that does not know it keeps the profile it had. A profile has none: each install is a new file, the earlier ones stay, and a profile is named by its digest.

**Why strict.** A digest names bytes. If two parsers could read the same bytes differently (a key given twice, a key written with an escape, a number written `20.0`), the digest would name two profiles. The text rules close each of those doors; each has an example the judge must refuse.

## 4. On the card

```mermaid
flowchart TD
  A[Pocket Habit opens] --> B{"Files named<br/>profile-date-time.json<br/>in Areas/Habits/profiles/?"}
  B -- none --> N["No profile:<br/>Pocket Habit as it is today"]
  B -- some --> C[Take the newest<br/>not dated after today]
  C --> D{The judge<br/>accepts it?}
  D -- yes --> E["In use.<br/>First day in use =<br/>the date in its name"]
  D -- no --> F[Passed over,<br/>named with its code]
  F --> G{An older file?}
  G -- yes --> C
  G -- no --> N
```

*Which profile is in use · scope: one reader, each time Pocket Habit opens · Last reviewed: 2026-12-18.*
The diagram shows that a bad file can never leave the reader without Pocket Habit: it falls back to the profile before it, then to none. It matters because a profile may come from a tool, a copy by hand or a conversation with an AI. Left out: how a file gets there, which is section 6.

| Rule | Statement | Status |
|---|---|---|
| S1 | A profile is a file `Areas/Habits/profiles/profile-YYYY-MM-DD-hhmm.json`; a second one installed in the same minute ends in `-2`, up to `-99`. Any other name in that folder is not a profile. | Proposed; established on a computer (`select_profile`) |
| S2 | Files are written once and never edited or deleted by the reader. Going back to an earlier profile is installing it again, as a new file. | Proposed; the reader's store already refuses to create over an existing file |
| S3 | The newest file that is not dated after today and that the judge accepts is in use. | Proposed; established on a computer |
| S4 | The date in its name is the profile's first day in use: the counts start there (rule C9). | Proposed; established on a computer |
| S5 | A refused or unreadable file is passed over and named with its code; older files below the one in use are not opened. | Proposed; established on a computer, with each of the 76 refused examples |
| S6 | Nothing derived is stored: no count, no streak, no state. Every number is computed again from the notes. | Proposed; the engine has no state |
| S7 | A declared camping period is a write-once note `Areas/Habits/config/period-<date>-<hhmm>.md` holding a first day and, optionally, a last one. Every period counts, not only the latest; for one first day the newest note wins (rule M10, added by Loop 028 on 2026-12-18). | Proposed; **not built, not prototyped**. The engine itself takes several periods (Loop 028's scenario with two is reached) |
| S8 | The day note gains one key, `mode`, written at the first save of the day (rule M6). | Proposed by Loop 028; **not built** |

**Why a date in the name and not a counter.** An earlier draft of D-094 numbered the files (`profile-r000001.json`). A dated name is what the reader already does for its habit list, needs no counter to keep, and gives the first day in use (C9) without a second file. The cost is that it trusts the reader's clock: as for every note, nothing is installed when the clock gives no plausible date (rule M9).

**What a card looks like.** `Areas/Habits/` then holds `config/` (habit lists, and periods), `profiles/`, and the dated folders of notes it holds today. The `habits` permission already covers the whole of `Areas/Habits/`.

## 5. Interpreting a profile with no network

```mermaid
flowchart LR
  P[The profile in use<br/>at most 8,192 bytes] --> J[Judge<br/>check_profile]
  N["The notes of Areas/Habits/<br/>check-ins, day notes, logs"] --> H["The reader's own history<br/>build_history, up to 90 days"]
  C["Camping periods<br/>and each day's mode"] -.not built.-> E
  J --> E[Engine<br/>compute_standing]
  H --> E
  E --> T["Today: mode, budget,<br/>each goal and limit"]
  E --> W[The week, the 28 days,<br/>the four weeks, one word]
```

*From the card to the numbers · scope: one day on one reader, or on a computer with the same files · Last reviewed: 2026-12-18.*
The diagram shows that the engine has two inputs, both on the card, and keeps nothing. It matters because it is what « local first » means here: the same files give the same numbers on a reader in a tent and on a computer. The dotted input is not built: today's notes hold no mode and no period, so the prototype takes them from a scenario file.

| What | How the prototype does it | Status |
|---|---|---|
| Judging the text | a strict scanner, then the shape, then the rules that compare fields; one stable code per rule | Established on a computer: 85 examples, each with its verdict written by hand first |
| The mode of a day | the day's own `mode`, else a declared camping period, else the profile's weekend days (M2 to M4) | Established on a computer (scenarios) |
| A day | open, noted, done; a day with no entry is never counted as zero (G3 to G9) | Established on a computer |
| The counts | this week, the 28 days, the four weeks before this one, days noted (C1 to C6) | Established on a computer |
| The word | `paused`, `starting`, `quiet`, `steady`, `building`, and « returned » (C7, C8) | Established on a computer |
| From a folder | the profile is picked by its name; the notes are read by `build_history`, the firmware's own function | Established on a computer (`test_on_a_folder`, `pbprofile today`) |
| From the reader's MCP answer | the same history taken from `pb_habit_summary`'s `structuredContent` | Established on a computer, with the real tool run in memory; **never run against a reader** |

**The evidence.** 19 scenarios, each a profile, a history and every expected number, all written by hand before the engine ran: Loop 028's nine and ten of this loop. The engine reaches all of them. It did not at first: Loop 028 ruled on 2026-12-18 that « returned » needs seven open days behind, the engine said it from one, and it was changed (section 12). One number in one of this loop's scenarios was first written wrong, by miscounting where the 28 days begin; the engine and rule C4 agreed against it, and it was corrected. 148 deliberate faults, one line each, were put into the judge, the engine and the choice of the profile in use: in the last run all 148 made a check fail, after earlier runs that did not (section 11).

**What it costs.** Measured on a 64-bit computer with a counting allocator; **not measured on an ESP32**, where pointers and text handles are half the size and the allocator is different.

| Step | Heap taken, 64-bit computer |
|---|---|
| Judging the largest profile (8,192 bytes), beyond the text itself | 14 KB at the peak, 3 KB kept at most |
| Refusing a file that is too large | 0.4 KB: it is refused before it is read as JSON |
| Computing a day (six goals and limits, 90 days of history) | under 1 KB |
| The answer as JSON | 3 to 4 KB |
| 90 days of history **as the prototype holds it** | 37 KB with six habits, 102 KB with twelve |

The last row is the warning. The prototype keeps each day's values under their habit keys as text: fine on a computer, too much beside the 88 KB of internal RAM the reader has free with the server up ([reader-mcp.md](reader-mcp.md), section 7). A port must compute from the firmware's own `HabitHistory`, which holds a value per habit position and which RC5 already builds for Trends and for `pb_habit_summary`; its size on the reader was not measured here.

**When.** On opening the Today page and after each save. Nothing is written, so nothing can be left half-written by a power cut, and a corrected past entry corrects every count at the next opening.

## 6. From Pocket Hub to the reader, in stages

| Stage | What travels | By what | Needs | Status |
|---|---|---|---|---|
| **0 · today** | Nothing is installed. The Hub keeps the profile on the computer and, if the owner paired it with `habits`, reads 90 days with `pb_habit_summary` and computes the counts itself | read-only tools that exist | RC5 or RC6 | Established on a computer; **never run against a reader** |
| **0 · today, a write** | The habit list of a profile, with `pb_habit_setup` | a tool that exists; needs `habits` and `write` | RC5 or RC6, **and the owner's separate approval of that write** | Established on a computer; not approved |
| **1 · read-only** | The profile in use and today's counts, read from the reader; a candidate profile, judged by the reader, nothing written | two new read-only tools | a new firmware | Proposed, not built |
| **2 · install** | A profile, written as a new dated file, after the owner pressed « yes » on the reader | one new tool and a screen | a new firmware, `habits` and `write`, the owner's approval of the feature and then of each install | Proposed, not built |

Stage 0 is what the mandate asked to stay within: read-only first. It is also useful on its own: the builder can show « this is how your last four weeks would read with this profile » before anything touches the reader.

```mermaid
sequenceDiagram
  autonumber
  participant O as Owner
  participant H as Pocket Hub (its process)
  participant R as Reader
  O->>H: chooses or builds a profile
  H->>H: judges it with the same examples as the reader
  H->>R: pb_habit_profile_check (the bytes)
  R-->>H: valid, its digest, what would change · or a code and a field
  O->>H: « install on my reader »
  H->>R: pb_habit_profile_install (the bytes, the digest of the profile it replaces)
  R-->>H: pending, a request id
  R->>O: shows habits, goals, limits, budgets: what changes
  O->>R: presses yes
  R->>R: writes profile-date-time.json, then the habit list
  H->>R: asks for the result
  R-->>H: installed, the file and its digest · or declined · or conflict
```

*Installing a profile, stage 2 · scope: one install, Hub and reader on the same Wi-Fi · Last reviewed: 2026-12-18.*
The diagram shows that the reader judges twice and the owner decides on the reader's screen, not on the computer. It matters because a paired agent must never be able to change what a person's day asks of them without that person holding the reader (rules A1, A2, A6). **Nothing in this diagram exists**: steps 3 to 12 are a design. Left out: pairing, which is in [reader-mcp.md](reader-mcp.md).

| Design point | Choice | Why |
|---|---|---|
| The install waits for a key press | The call answers `pending` with a request id; the Hub asks again, as it does for pairing (`GET /pair/<id>`) | The reader serves one connection at a time: a call that waited for a person would block everything else |
| `replaces` | The digest of the profile the Hub believes is in use, or `none` | If the reader's profile changed in between, the install answers `conflict` and writes nothing |
| Order of the two writes | The profile file first, then the habit list | A power cut between them leaves a profile whose habits are not all tracked yet: visible and repaired at the next opening, never the reverse |
| The size | 8,192 bytes of profile inside a request body limited to 65,536 | Room for the JSON-RPC envelope and escaping |
| What an agent can never do | install without the key press, edit or delete a profile, write any other file | The reader has no code path for it |

## 7. What MCP exposes

| Tool | Today | Stage 1 | Stage 2 | Permission |
|---|---|---|---|---|
| `pb_habit_summary` | the history, read-only | unchanged | unchanged | `habits` |
| `pb_read_note` on a profile file | reads it, if someone put it on the card | unchanged | unchanged | `habits` |
| `pb_habit_setup` | replaces the habit list | unchanged | unchanged | `habits` and `write` |
| `pb_habit_profile` (new, read-only) | — | the file in use, its digest, its first day in use, the files passed over with their codes, and today's counts | unchanged | `habits` |
| `pb_habit_profile_check` (new, read-only) | — | judges a candidate: `valid` or problems, each a code, a field and a sentence; writes nothing | unchanged | `habits` |
| `pb_habit_profile_install` (new) | — | — | asks the owner on the reader's screen, then writes | `habits` and `write` |

The names are proposals. Every new tool is authenticated like the nine that exist: HTTPS on the home network, the reader's key pinned, a bearer token from a pairing the owner approved on the reader. The two read-only tools would be marked `readOnlyHint: true`, so a Hub that calls only listed read-only tools ([reader-mcp.md](reader-mcp.md), section 10) could use them with no change of rule.

## 8. Compatibility

| With | What happens | Status |
|---|---|---|
| RC5 and RC6, no profile on the card | Nothing changes: the folder does not exist and no code looks for it | Read in the code |
| RC5 and RC6, a profile file copied onto the card by hand | Ignored by Pocket Habit; not indexed; readable by an agent with `habits` | Established on a computer (fixture 04) |
| RC5 and RC6, a profile's habit list sent with `pb_habit_setup` | Accepted as it is, for each of the nine valid examples and Loop 028's three presets | Established on a computer (`test_profile`; Loop 028 for its presets) |
| A day note that holds `mode`, read by RC5 | Read, with the same values; RC5 drops the line when it rewrites the note | Established on a computer by Loop 028 |
| A later firmware, a profile of format 2 | Refused with `bad_format`; the profile before it stays in use | Established on a computer (`format-2.json`) |
| A later firmware, back to RC5 or RC6 | The profile files stay on the card and are ignored again; the habit list last installed stays in use | Follows from the rows above; not tested as a sequence |
| The readiness score, the gauges, Trends | Not touched by a profile (rule C10) | Proposed; nothing in the prototype reads or writes them |

## 9. Limits

| Limit | Value | Where it comes from |
|---|---|---|
| A profile | 8,192 bytes, 8 levels of nesting | this format |
| Habits | 12; key 24 bytes; label 32 bytes | the reader (`kMaxHabits`, `kMaxHabitKeyBytes`, `kMaxHabitLabelBytes`) |
| Goals and limits together | 6, one per habit or signal | the format: what one screen holds |
| An amount | 1 to 1,440 for a goal, 0 to 1,440 for a limit; 99 for a count; 1 or 0 for yes/no; 6 to 9 for sleep | a day's minutes; the reader's own largest values |
| A budget | 0 to 960 minutes a day, per mode | the format |
| `minutes_each` | 0 to 240 | the format |
| The counts | 28 days and 4 weeks, fixed | the format, version 1 |
| How far back anything looks | 90 days | the reader's history (`kMaxHistoryDays`) |
| Profile files looked at in the folder | 256; beyond that the reader says so | the prototype (`kMaxProfileFiles`) |
| Dates the engine knows | years 2000 to 2199 | the prototype |

## 10. What the prototype shows of Loop 028's criteria

| # | Criterion, in short | Here | How |
|---|---|---|---|
| B-1 | the three presets are accepted as they are | **Met** | `pbprofile presets`: 3 valid, no field renamed |
| B-2 | each of the fourteen invalid profiles is refused for its rule and no other | **Met** | same run: 14 of 14, no code renamed |
| B-3 | each scenario is reached number for number | **Met** | same run: 7 of 7, no difference to report |
| B-4 | the mode of a day follows M1 to M4 and M7 | **Met on a computer** | those scenarios, `camping-until-switched-back`, `test_modes` |
| B-5 | every count from the profile and the notes on the card alone | **Met on a computer** | `test_on_a_folder`; `pbprofile today` on a folder. In no firmware |
| B-6 | a refused profile changes nothing | **Met on a computer** | `test_selection`: each refused example placed as the newest file, the earlier profile stays in use |
| B-7 | with no profile, the same notes and the same summary as before | **Not shown** | needs the firmware integration; today's code is untouched |
| B-8 | installing writes no existing note and deletes none; the habit list passes `check_habits` | **Half** | the list of every valid example passes `check_habits` and the real `pb_habit_setup`; picking a profile writes nothing. No install exists |
| B-9 | the day note gains `mode` and nothing else | **Not built** | Loop 028 showed RC5's parser reads such a note |
| B-10 | the readiness score and the gauges are the same with and without a profile | **Not shown** | nothing in the prototype touches them; needs the firmware integration |
| B-11 | reading needs `habits`; no request installs without an action on the reader | **Designed** | section 7; today no request can install at all |
| B-12 | one target per habit, six at most and the size limit, enforced by the reader | **Met in the judge** | `duplicate_target`, `too_many_targets`, `too_large`; the judge is the code a firmware would link |
| B-13 | no fixture holds a value from a real card | **Met** | made-up data; `make scan` |

## 11. How far the tests can be trusted

A test suite that passes says little until it is shown to fail when the code is wrong. One-line faults were written against the judge (64), the engine (72) and the choice of the profile in use (12), each built with the project's flags under ASan and UBSan, and each run against three checks: this contract's examples and scenarios, Loop 028's presets and scenarios, and the host tests. The list grew as the code did.

| Run | Faults | Caught | Not caught |
|---|---|---|---|
| 1. Loop 028's files and this contract's examples only | 114 | 87 | 24 missed; 3 faults did not compile |
| 2. With the host tests and seven scenarios | 129 | 127 | 2 missed |
| 3. With two more scenarios and tests | 134 | 133 | 1 fault could not be applied: the line it looked for had come to exist twice |
| 4. With the choice of the profile in use | 146 | 144 | 2 missed, both in that choice |
| 5. After those two corrections | 146 | 146 | 0 |
| 6. After Loop 028 ruled « returned » and the engine followed | 149 | 148 | 1 missed |
| 7. The code as committed | 148 | 148 | 0 |

What each run taught:

- **Run 1.** Of the 24 missed, 21 were rules that no scenario of either loop exercised; they are what this loop's scenarios are for.
- **Run 2.** Two real gaps: nothing checked « quiet » at exactly three open days, and nothing checked a weekly total one minute short of its number. Both now have a scenario worked out by hand and a unit test.
- **Run 3.** A fault that cannot be applied proves nothing, so the script reports it instead of counting it as caught. It was written again.
- **Run 4.** One survivor was a check written twice in the code: a file name is already refused when it holds a `/`, so the second test of the same thing was removed, and a test now uses a store that lists more than it was asked for. The other was a real gap: nothing checked that the card is never asked for more than 8,192 bytes of a file. A test now holds that.

- **Run 6.** The survivor removed « never while starting » from the code. Once « returned » needs seven open days behind, that condition can never matter: seven open days are more than the three of « starting ». It was removed, with the one for « paused », and a test now checks the property itself for every age of a profile and every time away. That test's first expectation was wrong, and mine: it forgot that only the 28 days before today are looked at; the engine was right.

In the last run, 49 faults were caught by all three checks, 62 by this contract and the host tests, 14 by Loop 028's files and the host tests, and 23 by the host tests alone. Loop 028's files in these runs are the copy of its first commit (`23b2db5`, 7 scenarios).

What this does not show: that the rules themselves are the right ones for a person. That is Loop 028's subject and the owner's decision.

## 12. Open points

| Point | What the prototype does | Who decides |
|---|---|---|
| « Returned » with fewer than seven open days behind | not said. **Ruled by Loop 028 on 2026-12-18** (C8, its commit `3cc420c`); the engine said it from one open day and was changed | settled between the streams; the owner has not approved the rules themselves |
| Days noted (C6) before the profile's first day in use | counted. **Confirmed by Loop 028** the same day | settled between the streams |
| « Returned » the first time a goal is ever met, once seven open days have passed | said (C8 as written). Loop 028 lists it as open: a stricter rule would ask for an earlier done day | the owner |
| A day that holds only a journal text | an entry, but seen only when the history is built with journals | the firmware port |
| A file dated after today | not in use until that day | the owner (it allows preparing a profile for Monday) |
| Whether the Hub may send the habit list with `pb_habit_setup` | not done; needs the owner's approval of that write | the owner |
| Where a camping period is stored (S7) | not prototyped; whatever is kept must satisfy M10 | the owner, with Loop 028 |
| Memory on the reader | not measured | the first firmware that links the judge |

## 13. Check it yourself

```sh
make test                     # judge, engine, selection, schema checker, both contracts
build/host/pbprofile check contracts/pocket-habit-profile/1/examples/valid/everyday.json
build/host/pbprofile scenario contracts/pocket-habit-profile/1/scenarios/*.json
build/host/pbprofile today <a folder laid out as the card> 2027-06-17
```

`pbprofile` reads files and prints. It writes nothing and talks to nothing.
