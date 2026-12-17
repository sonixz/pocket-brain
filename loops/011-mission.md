# Loop 011 — Pocket Habit, step 4: the life dashboard on the device (RC5) · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/011-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-011` · Repository: existing — inspect before changing · Size: large

## Objective
Port the logging half of the Loop 010 design from the browser simulator to the X4 Pro firmware, as release candidate RC5 (0.6.0):
- the Today page with a good habits section and a bad habits section;
- one tap to log and one tap to undo;
- the morning and evening routines, with pain and the priority of the day;
- timed sessions;
- the note format these need, with RC4 notes still readable.

The loop builds and packs RC5. Installing it on the device is a separate step that needs the owner's explicit go for that exact action.

## Context
- RC4 (0.5.0) is installed on the X4 Pro. Its Pocket Habit screen has a trends dashboard, a five-gauge check-in in popups and a habit log in popups.
- Loop 010 designed the next screens in tools/pbmock, a browser simulator of the 480 x 800 one-bit screen. The owner tried it and approved it: « j'adore ce que je vois ».
- The design and its sources are in docs/pocket-habit-ui.md and docs/pocket-habit-indicators.md; the decisions are in D-030 and D-031.
- Nothing of the new design is in the firmware yet. The simulator is HTML and JavaScript; the firmware is C++ on CrossPoint Reader.
- Pull requests #3, #4 and #5 are open and not merged. This loop's branch is stacked on loop-010.

## Request (user’s words)
> « OK, fac. Moi, j'aime ce que je vois. […] On est rendu à quoi, là ? Est-ce que tout ça est développé déjà ? Si on est rendu au RC5, let's go. Lance le RC5. Dis-moi quand il faut que je branche mon device. […] J'aimerais ça peut-être le dropper sur le RC5 sur mon device. »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- The notes stay ordinary Markdown on the card, readable without the device.
- Health data never leaves the card except to an agent holding the habits permission.

## Decisions
### Confirmed by the user — requirements
- **Start RC5:** Port the Loop 010 design to the firmware now. — The owner: « Lance le RC5. »
- **Indicators (D-031):** Motivation stays a gauge; good and bad habit sections; pain as a place and a strength; the owner's own drink unit; the priority of the day is one of the good habits and the evening asks whether it was kept; the same one-tap add on every tile; Social counts good moments; Family is its own habit. — The owner's answers of 2026-12-16.
- **The device works on its own:** Daily logging and reading need no agent and no network. An agent only adds text, settings and context. — The owner: « je veux pas trop rendre le device dépendant de Claude Code ».

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Split in two release candidates:** RC5 holds what logs (Today, routines, sessions, storage). RC6 holds what reads (new Trends pages, dots, detail, Guide). — Proposed to the owner before his go; he did not object. RC5 keeps the RC4 trends dashboard so nothing is lost.
- **Calm as a sixth gauge:** RC5 has six gauges: sleep, energy, mood, body, calm, motivation. — In the simulator the owner approved; never confirmed in words.
- **Steps and forms chosen by the agent:** Deep work adds 30 minutes a tap, the other habits 10; Family is a yes or no; the evening answer on the priority is yes, partly or no. — In the simulator the owner approved; listed as open questions.
- **Storage:** The device keeps one day note per day for its own entries and rewrites it; agents keep writing separate log notes; RC4 notes stay readable. — One file a day keeps the Today page fast and makes undo exact. To be recorded as a decision in this loop.
- **Interface text:** English and French strings of the Pocket Habit screens live in the Pocket Brain library, not in CrossPoint's string tables. — They can be tested on the computer and the patch to CrossPoint stays small.

### Deferred — do not build now
- **Merging pull requests #3, #4 and #5:** Not merged in this loop. — The owner has not answered. Nothing is merged without his word.
- **Context for an unusual period, the avatar, the side keys:** Later loops. — Backlog items 12 and the open questions of docs/pocket-habit-ui.md.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- RC4 device tests with the owner: a read-only agent must not see habit notes; pairing with the habits and write permissions; pb_habit_log, pb_habit_summary, pb_habit_setup.
- Pull requests #3 (rc2), #4 (loop-008) and #5 (loop-010) wait for the owner's merge decision.
- Loops 008, 009 and 010 have no report file and no devlog page yet.
- The owner asked for a solid pass on the project documentation after this: README, web site, screenshots, and the simulator page posted on the site.
- Open design questions for the owner: listed in docs/pocket-habit-ui.md.

## Scope
- lib/pb_memory: six gauges; the morning fields (hours slept, pain place and strength, priority); the evening fields (day rating, priority kept); two families of habits with a step and up to 12 habits; zero entries; sessions with a satisfaction answer; a day note the device rewrites; history built from RC4 notes, agent log notes and day notes together.
- A new library for the Pocket Habit screens: state, layout and taps written once in portable C++, drawing through a small canvas interface, with English and French text.
- firmware/overlay: the Pocket Habit activity draws that library on the reader's screen and feeds it taps, the clock and the card store. The RC4 trends dashboard stays reachable.
- MCP tools: pb_habit_summary, pb_habit_checkins, pb_habit_log and pb_habit_setup keep working and return the new fields.
- Host tests for the note format, the history and the screen flows by scripted taps; a host tool that draws every screen to an image for review against the simulator.
- A release candidate folder RC5 built by firmware/release.sh, with its size, hashes and source bundle.
- docs/pocket-habit.md, the decisions, STATUS.md, BACKLOG.md, the tracker, the report and a devlog page for this loop.

## Out of scope
- Any device write, erase, reset or serial port access. The install procedure is prepared, not run, until the owner gives his go for that exact step.
- The new Trends pages, the dots view, the detail page, the Guide and the journal tab (RC6).
- The context entry for an unusual period, the final avatar, navigation with the side keys only.
- The documentation and web site pass the owner asked for: the next loop.
- The archivist (D-028).

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the RC4 activity, the CrossPoint renderer and touch input, and the habit library before changing anything.
- **Plan:** Write the note format and the canvas interface first; state both in the decisions.
- **Build:** Keep the layout numbers of the simulator, so the two can be compared screen by screen.
- **Validate:** Run the host tests and the host screen images. The device run is not part of this loop: mark it not_run and carry it over.
- **Document:** Write the install and rollback steps for RC5 from the RC4 procedure, without running them.

## Acceptance criteria
- [ ] Experience: Logging a habit is one tap on its button; the last entry can be undone from the same page.
- [ ] Experience: The morning routine is one question per screen and takes about a minute; every question can be skipped.
- [ ] Experience: A session can be started in two taps and shows only the elapsed time while it runs.
- [ ] Experience: Nothing on the Today page needs Wi-Fi, a computer or an agent.
- [ ] Experience: The owner is told when to connect the device, and nothing is written to it before he says go.
- [ ] make test passes with new tests for the note format, the history and the screen flows.
- [ ] make lint, make format-check and make scan pass.
- [ ] Notes written by RC4 (check-ins, habit logs, habit configuration) are still read correctly: an existing test fixture proves it.
- [ ] A scripted host test completes the morning routine and the evening routine by taps alone and finds the expected values in the notes written.
- [ ] A scripted host test logs a habit with one tap, undoes it, and finds the day note back to its earlier state.
- [ ] A day with a logged zero and a day with nothing logged give different results in the history.
- [ ] Every RC5 screen is drawn to an image by the host tool, in English and French, and looked at next to the simulator.
- [ ] firmware/build.sh compiles the X4 Pro image and it fits the application slot.
- [ ] firmware/release.sh produces the RC5 folder with SHA256SUMS and the source bundle.
- [ ] The report says plainly that the screens were not run on the device, and lists what only the device can show.
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/011-mission.md` and the report as `loops/011-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-011.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- The screens cannot be run before the install: layout and touch are checked on the computer only, with approximate font metrics.
- Touch targets of about 4.5 mm on the bad habits row may be too small for a finger.
- A full screen refresh at each tap may make a ten-question routine feel slow.
- The firmware image must still fit the application slot.
- A rollback from RC5 to RC4 must not break RC4: it will ignore day notes, so entries made under RC5 would not show there.
- Rewriting a day note is not atomic on a FAT card: a power cut during the write could lose that day's device entries.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/011-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-011"
}
```
