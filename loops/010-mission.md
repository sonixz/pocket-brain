# Loop 010 — Pocket Habit, step 3: the life dashboard, designed in a simulator · Pocket Brain

> 2026-12-16 · Project: `pocket-brain` · Loop: `loop-010` · Repository: existing · Size: medium

## Objective
Design the next Pocket Habit interface before writing any firmware:
- a clickable browser simulator of the 480 × 800 one-bit screen;
- a small set of indicators chosen from well-being research;
- screenshots and a design document.

Nothing is installed on the device in this loop. RC4 stays.

## Request (owner's words)
> « J'aimerais que tu me beats l'interface. Il faut que ça soit un dashboard de vie. Va pas trop vite, mais brainstorm un peu. » — « J'aime la maquette. Tu pourrais faire des screenshots puis commencer à documenter. On pourrait simuler, ça c'est intéressant. » — « Je clique sur Morning Check-in, puis là, j'aurais des questions [...] plus de contexte, plus d'accompagnement. » — « Des sessions où on veut décrocher [...] des sessions de deep work satisfaisantes. J'aimerais ça être capable de les loguer. » — « J'aimerais qu'on soit bilingue, mais que l'anglais soit primary. [...] Fais des recherches sur le bien-être humain, sans tomber dans la complexité, mais quel indicateur on aurait besoin de consigner ? »

## Context
- RC4 (0.5.0) is installed on the X4 Pro. Its Pocket Habit screen works. The owner finds habit logging unclear and the dashboard too thin.
- The owner's own notes ask for a morning check-in and an evening check-out, entry in a few seconds, zero told apart from not recorded, no guilt, a personal avatar, and comparison with his own average.

## Decisions
### Confirmed by the owner
- **Design in a simulator first** (D-030). The next interface is drawn and tried in `tools/pbmock` before any firmware work.
- **Language.** The interface is bilingual. English is the primary language; French is available.
- **Guided routines.** A morning routine and an evening routine ask one question per screen, with a line of context, in a companion's voice. Every question can be skipped.
- **Sessions.** Deep work and unwinding are logged as timed sessions. A deep work session ends with one satisfaction question.

### Proposed by the agent, not confirmed
- **Indicator set** (D-031). Hours slept, six morning gauges (sleep, energy, mood, body, calm, motivation), pain, a day rating, and the good and bad habits. The first proposal replaced motivation by calm; the owner kept motivation the same evening, and asked for the good and bad sections, pain, his own drink unit and a dots view. Calm as a sixth gauge and the list of habits are still proposals.
- **Direction marks in Trends.** A neutral mark against the previous period. Loop 009 chose no arrows.

### Deferred
- **Port to the device (RC5).** Only after the owner has settled the indicators and tried the simulator. A device write needs its own explicit authorisation.

## Carried over
- RC4 device tests with the owner: a read-only agent must not see habit notes; pairing with the `habits` and `write` permissions; `pb_habit_log`, `pb_habit_summary`, `pb_habit_setup`.
- Pull requests #3 (`rc2`) and #4 (`loop-008`) wait for the owner's merge decision.
- The owner has not yet picked his own habits and units.

## Scope
- `tools/pbmock`: a single-file simulator of the Pocket Habit screens, in English and French, with example data only; a script that regenerates the screenshots.
- `docs/img/pocket-habit-ui`: screenshots of every screen.
- `docs/pocket-habit-indicators.md`: what to record and why, with sources and their limits.
- `docs/pocket-habit-ui.md`: the design, the device constraints it keeps, what RC5 would need, and the open questions.
- D-030 and D-031 in `DECISIONS.md`, the tracker and `STATUS.md`.

## Out of scope
- Any firmware change and any device write.
- The final avatar. The simulator shows an original placeholder.
- Navigation with the side keys only. The design is touch-first.
- The archivist (D-028).

## Acceptance
- The simulator opens from a file in a browser and every screen renders without an error.
- Both routines can be completed by taps alone, and the result appears on the Today page.
- Logging a habit takes one tap on its tile, and the last entry can be undone from the same page.
- A day with zero logged looks different from a day with nothing logged.
- Screenshots of all screens are in the repository, in English.
- Each proposed indicator names its source, and sources that could not be read are marked.
- Everything that changes an earlier decision is marked as a proposal for the owner.
- `make scan` passes; no personal data, device identifier or secret is in the commit.

## Risks
- The refresh delay and the touch-target sizes are estimates until tried on the device.
- One line a day on a 1 to 10 scale is a personal journal, not a validated or medical measure.
