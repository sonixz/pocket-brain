# Pocket Habit · check-in, trends, habits and journal (Loops 008 and 009)

Pocket Habit is the habit and well-being side of Pocket Brain (D-029). Everything it records is an ordinary note under `Areas/Habits/`:
- **check-ins** on the device: five gauges;
- **habit values and a journal**, from the device or from an agent through MCP.

The device shows the trends over 7, 30 or 90 days. An agent that holds the `habits` permission reads them; to write, it also needs the `write` permission.

```mermaid
flowchart LR
  A[Pocket Habit screen<br/>check-in, log a habit] --> C[Notes on the card<br/>Areas/Habits/]
  M[Agent: pb_habit_log<br/>values, journal] --> C
  C --> T[Dashboard<br/>7, 30, 90 days]
  C --> E{Agent permission}
  E -- read --> F[Habit notes hidden]
  E -- habits --> G[pb_habit_summary<br/>pb_habit_checkins]
```

The device side works without Wi-Fi. Notes written by an agent arrive while the Pocket Brain screen is open, and are indexed at once. What an agent sees depends on the permissions granted at pairing.

## On the device

- **Where:** Home → File Transfer → **Pocket Habit**. No Wi-Fi is needed.
- **Dashboard (opens first):** the last 7 days, or 30 or 90.
  - A header line, such as « 7 derniers jours - check-ins 5/7 ».
  - One row for each of the five gauges, the readiness score and each tracked habit.
  - Each row has its label, one bar per day and a summary: the average for gauges and readiness, the total for minutes and counts, the number of days for yes/no.
  - Gauge bars are scaled to 10. Readiness bars are scaled to 100. Habit bars are scaled to the period's highest value.
  - **Days without data have no bar**: they are never drawn as zero.
- **Menu (tap, or Confirm):** New check-in · Log a habit · 7 / 30 / 90 days.
- **Log a habit:** pick a habit, then a value. The choices depend on the unit:
  - minutes: 5, 10, 15, 20, 30, 45, 60, 90 or 120;
  - count: 1 to 10;
  - yes/no: Yes.

  This saves a log note, and the dashboard shows it at once.
- **Questions:** energy, sleep and recovery, mood, physical comfort and motivation, in that order.
  - Each one is a CrossPoint popup with **Skip** and 1 to 10, where 10 is the favourable state.
  - A tap picks a value. On boards with keys, the side keys move and Confirm picks.
  - Back, or a tap outside the dialog, leaves **without saving**.
- **Result:** « Check-in saved », the five answers, the readiness score and the note path. A tap goes back to the dashboard.
- **Clock:** the date and time come from the X4 Pro's clock chip (BM8563), which CrossPoint sets from the network.
  - If the clock does not give a plausible date (years 2024 to 2099), the screen says so and saves nothing. A note filed under a wrong date would mislead every trend.

## The note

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
tags: [checkin, habits]
---
# Check-in 2026-12-17 07:05

- Energy: 7/10
- Recovery: 6/10
- Mood: not recorded
- Comfort: 8/10
- Motivation: 5/10

Readiness: 61/100 (4 of 5 recorded). Subjective, not a medical measure.
```

- **One note per check-in.** A morning and an evening check-in are two notes. A second one in the same minute gets `-2`, `-3` or `-4`.
- **Skipped values.** A skipped gauge has no key in the front matter. Zero is not a valid value.
- **Readiness.** It is the mean of the answered gauges on 0–100 (1 → 0, 10 → 100), rounded, with at least 3 answers. It does not penalise skipped gauges.
- **Writing.** The note is written to a temporary name, then renamed (`HalNoteStore`), so a power cut never leaves half a note.

## Habits and journal notes

- **Which habits are tracked.** They are set in `Areas/Habits/config/habits-<date>-<time>.md`. The newest valid note wins; with none, the defaults apply: exercise (minutes), alcohol (count) and personal projects (minutes).
  - There are 1 to 8 habits.
  - Each habit has a key (`a-z`, `0-9`, `_`), a label of up to 32 bytes without commas, and a unit: `minutes`, `count` or `yes/no`.
  - An agent changes the list with `pb_habit_setup`. Earlier notes stay as they are.
- **Log notes.** Values and journal entries go to `Areas/Habits/<yyyy-mm>/<date>-<hhmm>-log.md`.
  - The front matter holds `type: habit-log`, the values, `journal: yes` when there is a text, and `source` (`device` or the agent's name).
  - The journal text, up to 4000 bytes, follows a `## Journal` heading.
- **Units and limits.** Values are whole numbers, 0 to 1440 for minutes, 0 to 99 for counts, 0 or 1 for yes/no.
  - Within a day, values add up; for yes/no, one « yes » makes the day « yes ».
  - When a day has several check-ins, each gauge is their mean.

## Through MCP

| Permission | What the agent sees |
|---|---|
| `read` | Every note **except** `Areas/Habits/`. Habit notes are left out of `pb_memory_search` and `pb_list_notes`, and `pb_read_note` refuses them. |
| `read` + `habits` | Everything, plus `pb_habit_checkins`. |
| `habits` alone | Only the habit tools that read; the notebook tools stay closed. |
| `habits` + `write` | Also `pb_habit_log` and `pb_habit_setup`. |

- **`pb_habit_checkins`** takes `{"limit": 1..200}` (default 14). It returns check-ins newest first, as text and as structured content: `date`, `time`, `path`, each answered gauge, `recorded` and `readiness`.
  - Its description tells the agent the data is subjective self-reports: describe trends and associations, never causes or diagnoses.
- **`pb_habit_summary`** takes `{"days": 1..90, "until": "YYYY-MM-DD", "journal": true}`. It returns one row per day, with the gauge means, readiness, habit values and journal entries, plus averages, totals and the number of days with a check-in. It is meant for trend questions: « comment était mon énergie cette semaine ? ».
- **`pb_habit_log`** (habits and write) takes `{"values": {"exercise": 30, "stretching": true}, "journal": "…", "date": "YYYY-MM-DD", "time": "HH:MM"}`.
  - Date and time default to now on the device. An unknown habit is refused, and the error lists the tracked ones.
  - It always writes a new note: it never edits an earlier one.
- **`pb_habit_setup`** (habits and write) takes `{"habits": [{"key", "label", "unit"}]}`.
- **Pairing with the permission:** `tools/pb-pair.sh '<QR text>' --habits`, with `--write` to log through conversation. The device's approval popup then reads « Read notes and daily check-ins ».
- **Writing:**
  - agents never write check-ins: the gauges come from the device only;
  - `pb_capture_note` still writes only to `Inbox/`.

## Limits and open points

- **Rollback.** A token with the `habits` permission is stored in NVS with a new bit. RC2.1 and older refuse the whole token file when they see it. So after a rollback, **every agent would have to pair again**.
- **Not encrypted.** The card is not encrypted, and flash encryption is off (D-007). Anyone holding the card can read the check-ins.
- **Trends are shown, not judged.** The dashboard has no arrows, no goals and no streaks. Comparisons and goals wait for the personal trial.
- **Not yet built:** the personal avatar, and settings for the five check-in questions.
- **Next design.** Loop 010 redraws these screens in a browser simulator and proposes a new set of indicators. See [pocket-habit-ui.md](pocket-habit-ui.md) and [pocket-habit-indicators.md](pocket-habit-indicators.md). None of it is on the device.
