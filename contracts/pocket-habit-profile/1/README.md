# pocket-habit-profile/1 · the contract of a Pocket Habit profile

A profile is one small JSON file that says what a person's Pocket Habit asks of a day: the habits on the Today page, the goals and limits, the three modes (weekday, weekend, camping) and the time each may take. This folder is the contract of that file: its shape, the examples a judge must accept and refuse, and the numbers an engine must reach.

**Status, 2026-12-18.** A proposal of Loop 026 (decisions D-093 to D-096, not approved by the owner). **No firmware reads a profile**: RC5 and RC6 take the habit list only. The judge and the engine here are a prototype on a computer (`lib/pb_profile`), linked into no firmware. The architecture is in [`docs/pocket-habit-engine.md`](../../../docs/pocket-habit-engine.md); the meaning of every count is in the rules of `docs/pocket-habit-presets.md` (Loop 028).

## One command

```sh
make test                                   # everything below is part of it
build/host/pbprofile check my-profile.json  # is this file a profile? exit 0 or 1
```

A refused file gets one line per problem: a stable code, the field, and a sentence.

```text
refused  examples/invalid/over-budget.json
  over_budget at modes.weekday.budget_minutes: the goals plan 50 minutes on such a day and the budget is 45
```

| Command | What it says |
|---|---|
| `pbprofile check FILE...` | valid, with the size and the SHA-256 of the bytes, or refused with its problems |
| `pbprofile habits FILE` | the profile's habit list as the arguments of the reader's `pb_habit_setup` tool |
| `pbprofile standing SCENARIO` | what the engine computes for a scenario, as JSON |
| `pbprofile scenario SCENARIO...` | every place where a scenario's `expected` and the engine differ |
| `pbprofile card DIR FILE DAY [FIRST]` | what that day asks, from a profile and a folder laid out as the reader's card |
| `pbprofile contract DIR` | this folder: every example against `expected.json`, every scenario |
| `python3 -I tools/pbprofile/check_schema.py DIR [FILE...]` | the same examples against `schema.json` alone, by a second, independent judge |

## The files

| File | What it is |
|---|---|
| `schema.json` | The shape, as JSON Schema 2020-12, with a small set of keywords |
| `examples/valid/` | 9 profiles a judge must accept, among them the smallest, one of exactly 8,192 bytes and one with every limit at its maximum |
| `examples/invalid/` | 76 files a judge must refuse, each for one rule |
| `expected.json` | For each example: the code the judge gives, what the schema alone says, and why, in a sentence. Written by hand before any judge saw the files |
| `scenarios/` | 10 days worked out by hand: a profile, a history, and every number the engine must reach |

## A profile, field by field

| Field | Type and limits | Meaning |
|---|---|---|
| `format` | `"pocket-habit-profile/1"` | Anything else is refused: a judge does not guess a later version |
| `id` | `a-z`, `0-9`, `-`; starts with a letter; 1 to 24 characters | A short name for tools. The identity of a profile is the SHA-256 of its bytes, not this |
| `name.en`, `name.fr` | 1 to 32 characters each, no control character | Shown on the reader |
| `summary.en`, `summary.fr` | 1 to 160 characters each | One or two sentences |
| `habits` | 1 to 12 | The list of the Today page, in order. Each: `key` (`a-z`, `0-9`, `_`; starts with a letter; at most 24), `label` (at most 32 **bytes**; no comma, bracket, quote or `#`), `unit` (`minutes`, `count`, `yes/no`), `kind` (`good`, `bad`), `step` (0 to 120; above 0 only for minutes) |
| `weekend_days` | 0 to 7 of `mon` … `sun`, each once | The days whose mode is `weekend` |
| `modes.weekday`, `.weekend`, `.camping` | all three, each `budget_minutes` 0 to 960 and `routine` `full` or `short` | The time the goals may plan on such a day |
| `goals` | each: `habit` **or** `signal` (`checkin`, `priority_kept`, `sleep_hours`); `count` `days` or `total`; `amounts` for 1 to 3 modes, 1 to 1,440; `days_per_week` 1 to 7 when counted in days; optional `minutes_each` 0 to 240 | A mode with no amount pauses the goal on such days |
| `limits` | each: `habit`; `amounts` for 1 to 3 modes, 0 to 1,440; `days_per_week` 1 to 7 | Always counted in days: a day is within the limit when its value is at most the amount |
| `consistency` | `window_days` 28, `weeks` 4 | Fixed in this version; written so that a later version can change them openly |
| `x` | optional object, free | For the tool that made the profile. The reader ignores it; it counts in the size and in the digest |

Nothing else may appear: an unknown field is refused, not ignored. A field is either present with a value of its type or absent; `null` is neither.

## The text itself

A profile is identified by the SHA-256 of its bytes, so two readers must never understand the same bytes differently. The text is read strictly:

| Rule | Limit |
|---|---|
| Size | at most 8,192 bytes |
| Encoding | UTF-8, no byte-order mark |
| JSON | RFC 8259 and nothing more: no comment, no single quote, no trailing comma, no leading zero, nothing after the document |
| Keys | no key twice in one object; no key written with an escape |
| Nesting | at most 8 levels, `x` included |
| Whole numbers | written without a fraction and without an exponent: `20`, never `20.0` or `2e1` |

## The codes

One code per rule. A file in `examples/invalid/` gets its code and no other.

| Code | The rule | An example |
|---|---|---|
| `too_large` | more than 8,192 bytes | `too-large.json` |
| `not_json` | the text is not strict JSON (table above) | `key-twice.json`, `not-utf8.json` |
| `bad_format` | `format` is missing or is not `pocket-habit-profile/1` | `format-2.json` |
| `bad_shape` | a field is missing, unknown, of the wrong type or out of its range | `unknown-field.json`, `fraction.json` |
| `bad_habit` | the reader's own check of the habit list refuses it: a reserved key, a label over 32 bytes, a step on a habit that is not in minutes | `reserved-key.json`, `label-over-32-bytes.json` |
| `duplicate_habit` | two habits share a key | `duplicate-habit.json` |
| `unknown_habit` | a goal or a limit on a habit that is not in the list | `unknown-habit.json` |
| `duplicate_target` | two goals or limits on the same habit or signal | `two-goals-one-signal.json` |
| `wrong_kind` | a goal on a habit to watch, or a limit on a good habit | `limit-on-good-habit.json` |
| `bad_count` | counted in days with no `days_per_week`; a total with one; a total on a yes/no habit or on a signal | `total-on-yes-no.json` |
| `bad_amount` | an amount the reader can never hold: a yes/no goal that is not 1, a yes/no limit that is not 0, a count above 99, a sleep goal outside 6 to 9, a check-in or priority goal that is not 1 | `count-over-99.json`, `sleep-goal-of-ten.json` |
| `bad_minutes_each` | `minutes_each` on a habit already in minutes, or on sleep | `minutes-each-on-minutes.json` |
| `unreachable_days` | more days a week than the goal has open days in a week with no camping | `unreachable-days.json` |
| `too_many_targets` | more than 6 goals and limits together | `seven-targets.json` |
| `over_budget` | the goals open in a mode plan more minutes than that mode's budget | `over-budget.json`, `over-budget-by-times.json` |

The budget is judged last and only on a profile with no other problem: a sum over fields that are themselves wrong would mislead.

## The schema is half of the judge

`schema.json` says the shape. It cannot say a rule that compares two fields, nor a rule about the text. `expected.json` says so file by file, in its `schema` column:

| `schema` | Meaning | Files |
|---|---|---|
| `unreadable` | refused as text, before any schema | 12 |
| `invalid` | the schema refuses it | 36 |
| `valid` | **the schema lets it through, and the judge refuses it** | 28 |

So a builder that validates with the schema alone will produce profiles the reader refuses. Use the judge, or reach the same verdicts on these files.

A general JSON Schema validator also takes `20.0` for the integer 20. `tools/pbprofile/check_schema.py` does not: it reads the text strictly first, and it refuses a schema that uses a keyword it does not implement, so it can never answer « valid » by not understanding.

## The scenarios

A scenario is a profile, a first day in use, today's date, the camping periods and the days noted; `expected` is what the engine must compute, number for number and word for word. Same format as Loop 028's scenarios. The ten here pin what those left open when they were written:

| Scenario | What it pins |
|---|---|
| `camping-until-switched-back` | a period with no last day; the 7 of rule C2 when a goal has no open day in an ordinary week; a week with no open day and a week begun before the first day are not among the four; an entry on a day that is not open |
| `third-day-of-a-profile` | notes made before the profile add to nothing of the profile's; today counts among the open days only once it is done |
| `quiet-after-a-week-away` | « quiet » needs three open days; a rate met exactly is « steady »; ⌈5 × 5 ÷ 7⌉ = 4 |
| `three-open-days-of-silence` | « quiet » at exactly three open days |
| `a-total-met-to-the-minute` | a total's rate met exactly; an entry seven days old still counts for « quiet » |
| `a-week-one-minute-short` | 209 of 210 is not reached, in the week and over the 28 days |
| `weekends-away-no-return-yet` | « returned » looks at seven open days, across the 28 days |
| `second-day-done` | never « returned » while « starting » |
| `back-with-no-open-day-behind` | with no open day in the 28 days before today, « returned » is not said |
| `six-open-days-are-not-a-return` | « returned » needs seven open days behind: six, none of them done, are not a return. Rule C8 as Loop 028 ruled it on 2026-12-18; the first engine of this loop said otherwise and was changed |

## Where this differs from Loop 028's files

The shape of a profile is Loop 028's, field for field: its three presets are valid here as they are, its fourteen invalid files get the code it names, and its nine scenarios are reached number for number (its commit `3cc420c`, run from a copy). This contract adds:

| Addition | Why |
|---|---|
| `too_large`, `not_json` and the strict text | the identity of a profile is the digest of its bytes |
| `bad_habit` | the reader's own `check_habits` has the last word on a habit list |
| `bad_amount` for a check-in or priority goal other than 1 | such a goal could never be done |
| `bad_minutes_each` for `minutes_each` on sleep | sleep takes no time from the day's budget |
| `too_many_targets` counts goals and limits together | six lines is what a screen holds |
| the optional `x` | a builder needs a place of its own that no reader has to understand |

Three readings this engine first had to choose alone were ruled by Loop 028 on 2026-12-18 (C6, C8 and C11 of its commit `3cc420c`). « Returned » needs at least seven open days behind: that changed this engine, which said it from one. The two others stand as the engine had them: days noted (C6) include days before the profile's first day in use, and no count looks further back than the reader's own history, 90 days.

## Adding an example

The files under `examples/` are stored byte for byte (`-text` in `.gitattributes`): a profile is named by the digest of its bytes, and some examples are about those bytes, such as the carriage return at the end of `written-otherwise.json`.

Write the file, then write its verdict in `expected.json` **before** running a judge: the code, what the schema alone says, and why in one sentence. `make test` fails on a file with no verdict.
