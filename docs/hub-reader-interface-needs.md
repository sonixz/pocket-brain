# What Pocket Hub's screens need from the reader (Loop 026)

For the people building the Hub's « My device / MCP » section (Hub stream, Loop 025) and the « Build your own Pocket Habit » builder (UX stream, Loop 027). It says what the reader can and cannot do, so that no screen promises more. It decides nothing about layout or wording beyond the facts a sentence must not contradict.

Sources: [reader-mcp.md](reader-mcp.md) and [`contracts/reader-mcp/1/contract.json`](../contracts/reader-mcp/1/contract.json) for the server; [pocket-habit-engine.md](pocket-habit-engine.md) and [`contracts/pocket-habit-profile/1/`](../contracts/pocket-habit-profile/1/README.md) for profiles. Everything here was established on a computer or measured with RC5 as those documents say; **RC6 has never run on a reader**.

## 1. Three sentences no screen may contradict

1. **The reader answers only while its Pocket Brain screen is open.** A reader that is reading a book, asleep or out of Wi-Fi does not answer, and that is not an error.
2. **Today a profile cannot be installed on a reader.** Only the list of habits can be sent, and that is a write the owner has not approved.
3. **RC6 has never run on a reader.** Anything RC6 adds (the idle stop, the portal) is « built, not tried on a reader ».

## 2. The « My device / MCP » section

### States to show

The nine states, what each is seen as and what to say are in `contract.json` under `states`. The screen needs a place for each:

| State | The person needs to see | Never |
|---|---|---|
| `no_address` | where to find the address: on the reader's Pocket Brain screen | a search that looks like it will find the reader by itself |
| `unreachable` | « The reader does not answer: open Pocket Brain on the reader » | « broken », « offline », or anything about the token |
| `not_this_reader` | that the key changed, that **nothing was sent**, and that pairing again happens with the reader in hand | a button that accepts the new key in one click |
| `not_paired` | the three things to do on the reader: open the screen, choose « Pair agent », approve | — |
| `waiting_for_the_owner` | a countdown: the code lives 120 seconds from the moment the owner opened pairing | a spinner with no end |
| `refused` | which of: denied on the reader, expired, wrong code | a generic « error » |
| `connected_read_only` | the firmware version, the permissions kept from pairing, the tools offered | « synced », « up to date » |
| `token_refused` | that this computer was removed on the reader, or the reader was reset | a retry |
| `asked_to_wait` | how many seconds | a retry before then |

### Facts the layout must leave room for

| Fact | Consequence for the screen |
|---|---|
| Pairing shows a pin (44 characters) to compare with the reader's screen | room for it in a type that can be compared line by line; when the owner pasted the pairing text, the comparison is already done and can be said so |
| A token is given once, within 60 seconds of the approval | the Hub stores it itself; **no field ever shows a token and nothing asks the owner to paste one** |
| The reader lists paired agents by name and by token id (`tk_` and 8 characters) | show the token id: it is how the owner finds this computer in the reader's list |
| Only the owner can revoke, on the reader | « Forget this reader » must say that it only forgets on this computer, and how to remove it on the reader |
| Permissions are `read`, `habits`, `write` | `habits` is a tick the owner makes, with one sentence saying it covers health-related notes; `write` is not offered |
| One connection at a time; a call with its own handshake took 0.41 to 0.49 s on the owner's network (RC2.1) | no live refresh; a « Refresh » the person presses, and never two requests at once |
| After 5 refused attempts from this computer the reader makes everyone at that address wait, a valid token included | never retry a refused token; show the wait |
| The server stops after 15 quiet minutes on RC6 (a setting on the reader) | after a silence, « open Pocket Brain on the reader » is the normal message, not a fault |
| Four known defects ([reader-mcp.md](reader-mcp.md) §9) | the tool list the reader gives a `habits`-only token is too wide: show the Hub's own list, not the reader's |

### Never shown as real

- A battery level, free memory, or the time left before the server stops: the reader has no tool for them.
- « Connected » for a reader that was reachable a minute ago: say when it last answered.
- Any RC6 behaviour as observed.

## 3. The builder: « Build your own Pocket Habit »

### What the form must enforce, so the reader never refuses its output

The limits are one table in the [contract](../contracts/pocket-habit-profile/1/README.md). The ones a form is most likely to miss:

| Limit | Detail |
|---|---|
| A habit's label | 32 **bytes**, not characters: « Étirements du soir » is 18 characters and 19 bytes; an accented letter costs two. No comma, bracket, quote or `#` |
| A habit's key | `a-z`, `0-9`, `_`, starts with a letter, 24 at most, and not a word the reader keeps for itself (`energy`, `mood`, `sleep_hours`, `priority`, …): let the judge say so |
| The step | only for a habit in minutes; 0 otherwise |
| Goals and limits | six together, one per habit or signal |
| A goal on a habit to watch, a limit on a good habit | refused: the form should not offer them |
| Amounts | 99 at most for a count; 1 for a yes/no goal, 0 for a yes/no limit; 6 to 9 for sleep |
| Days a week | never more than the days the goal is open in a week with no camping |
| The time budget | per mode; **a profile over budget cannot be saved**: show the sum as the person edits |
| Size | 8,192 bytes with everything in it, `x` included |

### Validating

- **Use the judge, not the schema alone.** 28 of the 76 refused examples pass the JSON Schema. A builder in another language must reach the verdict of `expected.json` on all 85 examples, and the numbers of the scenarios if it shows counts.
- **Each problem is a code, a field and a sentence** (`over_budget at modes.weekday.budget_minutes: the goals plan 50 minutes on such a day and the budget is 45`). The code is stable and can carry a translation; the field says where to put the mark. There are fifteen codes.
- **The AI conversation's output goes through the same judge** as a form's. A profile from a model is a candidate, never trusted; show the judge's sentence, not the model's opinion of its own file.
- **`x`** is the builder's own place (the conversation's summary, the preset it started from). The reader ignores it. It must not hold a secret: the file is readable by any agent paired with `habits`.

### What can be shown, and with what label

| The screen shows | Label it needs |
|---|---|
| A profile, its goals, its budgets | « On this computer. Not on your reader. » |
| « Your last four weeks with this profile », computed from `pb_habit_summary` | needs `habits`; « computed by Pocket Hub from your reader's history »; never « your reader says » |
| The words `starting`, `building`, `steady`, `quiet`, `paused`, « returned » | Loop 028's wording rules apply: no streak, no score, no red |
| « Send the habits to my reader » | **not available**: a write, not approved by the owner. If approved later: it replaces the list on the reader, keeps every earlier entry, and needs a pairing with `habits` and `write` |
| « Install this profile on my reader » | **does not exist**. Not greyed out as if it were coming next week: absent, or « needs a future firmware » |
| The profile in use on the reader | unknown to the Hub today, unless the owner copied a file to the card by hand and the Hub reads it with `pb_read_note` |

### Three questions the builder will meet

| Question | Answer today |
|---|---|
| Can a person keep several profiles? | Yes, on the computer, each named by its digest. On the reader (designed): each install is a new dated file, the newest valid one is in use, the earlier ones stay |
| What happens to the counts when the profile changes? | They start again on the new profile's first day; the notes and Trends keep everything (rule C9) |
| Can a profile be prepared for a later day? | In the design, a file dated after today is not in use until that day. An open point for the owner |

## 4. What each stream can check without a reader

```sh
make e2e     # the Hub's client or its mock against the reader's recorded exchanges (see reader-mcp.md §13)
make test    # every profile example and scenario; a builder's output with: build/host/pbprofile check FILE
```
