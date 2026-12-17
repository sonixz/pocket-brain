# Pocket Habit · the life dashboard on the device (Loops 008 to 011)

Pocket Habit is the habit and well-being side of Pocket Brain (D-029). This page describes **RC5** (firmware 0.6.0, Loop 011): the screens designed in the browser simulator in Loop 010, now built for the reader.

> **State on 2026-12-17:** RC5 is installed on the owner's reader: written and verified by digest that day. The owner says it works well (« ça marche vraiment bien », 2026-12-17); his item-by-item checks on the panel are not written up yet, and the open anomalies are in [BACKLOG.md](../BACKLOG.md) item 16. RC4, which it replaces, is described at the end of this page. What the checks on a computer cannot show is listed under [Limits and open points](#limits-and-open-points).

Everything Pocket Habit records is an ordinary note under `Areas/Habits/` on the card:
- **check-ins**: six gauges from 1 to 10, one note per check-in;
- **the day note**: the device's own page for one day, with the habits, the sessions and the answers of the routines;
- **log notes and a journal**, written by an agent through MCP.

```mermaid
flowchart LR
  T[Today page<br/>one tap on a tile] --> D[Day note<br/>one per day, rewritten]
  R[Morning and evening<br/>routines] --> D
  R --> K[Check-in note<br/>one per check-in]
  Q[Quick check-in] --> K
  M[Agent: pb_habit_log<br/>values, journal] --> L[Log notes]
  D --> H[History<br/>one row per day]
  K --> H
  L --> H
  H --> P[Today and Trends pages]
  H --> S[Agent: pb_habit_summary]
```

The device side works without Wi-Fi and without an agent. An entry is on the card before the page shows it. An agent that holds the `habits` permission reads the same history; to write, it also needs `write`.

![The Today page, as drawn by tools/pbshots with the reader's fonts and made-up data](img/pocket-habit-rc5/today.png)

More screens: [img/pocket-habit-rc5/](img/pocket-habit-rc5/). They are drawn on a computer by the code the firmware runs, with made-up data. They are not photos of the device.

## On the device

**Where:** Home → File Transfer → **Pocket Habit**. The screens are in English, or in French when the reader is set to French.

| Screen | What it does |
|---|---|
| **Today** | Readiness and the six gauges of the day, the good habits, the bad habits, and a bar that confirms the last entry. |
| **Morning routine** | About ten questions, one per page: hours slept, sleep quality, energy, mood, body, pain, calm, motivation, what the evening before left open, and the priority of the day. |
| **Evening routine** | The priority (kept, partly, not), a rating of the day, then only the habits that were not logged. |
| **Quick check-in** | The six gauges on one page. A line can stay empty. |
| **Minutes sheet** | Opens from a minutes tile: start a session, or add time already spent. |
| **Session** | A calm page with the minutes of the running session. Deep work asks afterwards whether the session was satisfying. |
| **Trends** | One bar per day over 7, 30 or 90 days: readiness, the gauges, then each habit. |

### The Today page

- **Good habits** are large tiles. Up to eight are shown; with seven or eight, the first one is a wide tile.
- **Bad habits** are a row of four small tiles. The header counts the days of the week without any of them.
- **One tap on the button of a tile adds one step**: 30 minutes of deep work, 10 minutes for the other minutes habits, 1 for a count, « done » for a yes/no.
- **A tap on the rest of a minutes tile opens the sheet**, for another amount or a timed session.
- **The bar at the bottom** shows the last entry with an **Undo** button. Undo removes entries one at a time, newest first.
- **The top card** offers the morning routine until the first check-in of the day. From 18:00 it offers the evening routine.
- **The arrow at the top left** leaves Pocket Habit. So does Back.

### What a tap writes

| Action | Note written |
|---|---|
| Tap on a tile, minutes sheet, Undo | The day note is rewritten. |
| Start, end or discard a session | The day note is rewritten. A running session is a line in it, so it survives sleep and a restart. |
| Quick check-in | A new check-in note. |
| Routine, on **Save** | A new check-in note for the gauges, and the day note. « Last night » answers go to the day note of the day before. |

- **A routine writes nothing before Save.** Back from its first question leaves it.
- **« No » is recorded.** An answer of zero is a logged zero. A skipped question leaves nothing. The trends keep the two apart.
- **If the card refuses a write**, the page says « Could not save to the card » and shows the values the card holds.
- **Clock:** if the reader's clock does not give a plausible date (years 2024 to 2099), Pocket Habit says so and saves nothing.
- **Midnight:** a routine begun before midnight is saved on the day it is about. A session that runs over midnight is counted on the day it ends.

## The notes

### Check-in

```markdown
---
title: Check-in 2026-12-17 07:05
type: checkin
date: 2026-12-17
time: "07:05"
energy: 7
recovery: 6
comfort: 8
motivation: 5
calm: 7
tags: [checkin, habits]
---
# Check-in 2026-12-17 07:05

- Sleep quality: 6/10
- Energy: 7/10
- Mood: not recorded
- Body: 8/10
- Calm: 7/10
- Motivation: 5/10

Readiness: 62/100 (5 of 6 recorded). Subjective, not a medical measure.
```

- **One note per check-in**, never changed afterwards. A second one in the same minute gets `-2`, `-3` or `-4`.
- **The keys are those of RC4, with `calm` added.** `recovery` is shown as sleep quality and `comfort` as body. Notes written by RC4 are read as they are.
- **Skipped values** have no key. Zero is not a valid value.
- **Readiness** is the mean of the answered gauges on 0–100 (1 → 0, 10 → 100), rounded, with at least 3 answers.

### Day note

```markdown
---
title: Day 2026-12-17
type: habit-day
date: 2026-12-17
time: "21:04"
sleep_hours: 7
pain_place: back
pain: 3
priority: deepwork
kept: 1
day: 7
evening: yes
deepwork: 110
unwind: 10
reading: 20
family: 1
alcohol: 0
scrolling: 30
sessions: [deepwork 0910 50 3, deepwork 1400 60 2, unwind 1100 10 0]
source: device
tags: [habits, day]
---
# Day 2026-12-17

- Sleep: 7 h
- Pain: back, 3/10
- Priority of the day: Deep work (kept: partly)
- Satisfied with the day: 7/10

## Habits

- Deep work: 110 min
- Break: 10 min
- Reading: 20 min
- Family: yes
- Alcohol: 0
- Scroll: 30 min

## Sessions

- 09:10 Deep work, 50 min, moved forward
- 14:00 Deep work, 60 min, so-so
- 11:00 Break, 10 min
```

- **Path:** `Areas/Habits/<yyyy-mm>/<yyyy-mm-dd>-day.md`. One per day.
- **It is the only note the device rewrites** (D-032). Each entry writes the whole note under a temporary name, then puts it in place.
- **`time`** is when it was last written.
- **`sleep_hours`** is 5 to 9, where 5 means « under 6 » and 9 « 9 or more ».
- **`pain_place`** is `none`, `head`, `back`, `neck`, `joints` or `other`. **`pain`** is 0 to 10.
- **`kept`** is 0 (no), 1 (partly) or 2 (yes). **`day`** is the rating of the day, 1 to 10.
- **`sessions`** lists the habit, the start, the minutes and the answer: 3 moved forward, 2 so-so, 1 not really, 0 not asked. Their minutes are already in the habit values.
- **`running`**, when present, is the session in progress: habit, date, start, and a target in minutes or 0.
- **A damaged line is dropped on its own**; the rest of the note is still read.

### Habits and journal notes from an agent

- **Log notes** go to `Areas/Habits/<yyyy-mm>/<date>-<hhmm>-log.md`: `type: habit-log`, the values, `journal: yes` when there is a text, and `source`. The journal text, up to 4000 bytes, follows a `## Journal` heading. An agent always adds a note; it never changes one.
- **Within a day everything adds up:** the day note and every log note. For yes/no, one « yes » makes the day « yes ». When a day has several check-ins, each gauge is their mean.

### Which habits are tracked

They are set in `Areas/Habits/config/habits-<date>-<time>.md`. The newest valid note wins. With none, the defaults apply:

| Family | Habits (key, unit, step of one tap) |
|---|---|
| Good | Deep work (`deepwork`, minutes, 30) · Break (`unwind`, minutes, 10) · Exercise (`exercise`, minutes, 10) · Time outside (`outside`, minutes, 10) · Reading (`reading`, minutes, 10) · Family (`family`, yes/no) · Social (`connection`, count) |
| Bad | Alcohol (`alcohol`, count) · Spice (`herb`, count) · Junk food (`junkfood`, count) · Scroll (`scrolling`, minutes, 10) |

- **1 to 12 habits.** The Today page shows at most eight good ones and four bad ones.
- Each habit has a key (`a-z`, `0-9`, `_`), a label of up to 32 bytes without commas, a unit (`minutes`, `count` or `yes/no`), a kind (`good` or `bad`) and, for minutes, a step from 0 to 120. A step of 0 opens the sheet.
- **A label is translated only when it is the built-in one.** A label of the owner's own is shown as it is, in both languages.
- **Timed sessions** exist for deep work, break, exercise, time outside and any good minutes habit the device does not know. Only deep work asks whether the session was satisfying; only break offers 10 and 15 minutes.
- **A config note written by RC4** has no `kinds` and no `steps`: it is still read, and built-in keys take their usual family and step.

## Through MCP

| Permission | What the agent sees |
|---|---|
| `read` | Every note **except** `Areas/Habits/`. Habit notes are left out of `pb_memory_search` and `pb_list_notes`, and `pb_read_note` refuses them. |
| `read` + `habits` | Everything, plus `pb_habit_checkins`. |
| `habits` alone | Only the habit tools that read; the notebook tools stay closed. |
| `habits` + `write` | Also `pb_habit_log` and `pb_habit_setup`. |

- **`pb_habit_checkins`** takes `{"limit": 1..200}` (default 14). It returns check-ins newest first, with the six gauges, `recorded` and `readiness`.
  - Its description tells the agent the data is subjective self-reports: describe trends and associations, never causes or diagnoses.
- **`pb_habit_summary`** takes `{"days": 1..90, "until": "YYYY-MM-DD", "journal": true}`. One row per day:
  - the gauge means, readiness, habit values and journal entries;
  - new in 0.6.0, from the day note: `sleep_hours`, `pain_place`, `pain`, `priority`, `priority_kept`, `day_rating` and `sessions` (`count`, `satisfying`);
  - then averages, totals and the number of days with a check-in.
- **`pb_habit_log`** (habits and write) takes `{"values": {"exercise": 30, "family": true}, "journal": "…", "date": "YYYY-MM-DD", "time": "HH:MM"}`. Date and time default to now on the device. An unknown habit is refused, and the error lists the tracked ones.
- **`pb_habit_setup`** (habits and write) takes `{"habits": [{"key", "label", "unit", "kind", "step"}]}`; `kind` and `step` are optional.
- **Pairing with the permission:** `tools/pb-pair.sh '<QR text>' --habits`, with `--write` to log through conversation.
- **What agents cannot do:** write a check-in, or change the day note. The server is not given the means to rewrite a note (D-032). `pb_capture_note` still writes only to `Inbox/`.

## How the screens are built and checked

```mermaid
flowchart TB
  SIM[Browser simulator<br/>tools/pbmock] -- texts EN and FR --> UI
  UI[lib/pb_ui<br/>screens and taps, plain C++] --> FW[Reader activity<br/>draws with the reader's renderer]
  UI --> TST[test_ui<br/>taps on a card held in memory]
  UI --> IMG[tools/pbshots<br/>PNG of every screen,<br/>with the reader's fonts]
```

- **`lib/pb_ui`** holds every screen and every decision about what a tap does. It draws through a small `Canvas` interface, takes taps as coordinates and the time as an argument, and knows nothing about the reader.
- **The firmware activity** is a thin host: it maps `Canvas` to the reader's renderer, passes taps and Back, and gives the time.
- **`make test`** runs the same screens with taps on a card held in memory: both routines, one-tap logs and Undo, sessions, midnight, a card that refuses writes.
- **`make shots CROSSPOINT_DIR=<reader source>`** draws every screen to `build/pbshots/`, in English and in French, with the reader's own font tables. It fails if a font lacks a character the screens use. See [tools/pbshots/README.md](../tools/pbshots/README.md).
- **The interface texts** are generated from the simulator: `node tools/pbmock/export-strings.js`.

## Limits and open points

**Not checked item by item on the device yet.** RC5 was installed on 2026-12-17; the owner says it works well but has not reported each point below. On a computer the screens are drawn with the reader's fonts and driven by taps, but these need the device:
- the look of the two greys and of thin frames on the panel, and ghosting after many fast refreshes;
- whether every button is easy to hit with a finger;
- how long the card takes: opening reads 31 days, an entry rewrites one note, a check-in reads the 31 days again;
- the clock check once a minute while a session runs.

**Known limits.**
- **What RC5 leaves for RC6:** the dots view and the other Trends pages, the detail page of a habit, the Guide, the journal tab, and the final companion drawing.
- **The context of an unusual period** (backlog 12) is not built.
- **The drink size** shown by the simulator is not on the device: alcohol is a plain count.
- **A rewrite is two steps on the card** (remove, then rename). A power cut between them leaves the new note under its temporary name; Pocket Habit puts it back in place when it opens.
- **Undo** covers the entries made since Pocket Habit was opened, and not those of a saved routine.
- **Rollback to RC4:** it ignores day notes, so their habits vanish from its dashboard, and it refuses a config with more than 8 habits (it then uses its defaults). No note is lost. As before, RC2.1 and older refuse a token file that holds the `habits` permission.
- **Not encrypted.** The card is not encrypted, and flash encryption is off (D-007). Anyone holding the card can read the notes.
- **Trends are shown, not judged:** no goals, no streaks.

## RC4, on the device today

RC4 (0.5.0, Loop 009) opens on a dashboard of bars over 7, 30 or 90 days. A tap opens a menu: New check-in (five gauges, one popup each), Log a habit (pick a habit, then a value from a list), and the period. It writes one log note per entry. RC5 reads everything RC4 wrote.
