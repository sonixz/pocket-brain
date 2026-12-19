# Pocket Hub and the real reader

How Pocket Hub reaches the owner's X4 Pro, what it does there and what it never does. The design is D-070 (proposed); built in Loop 024 (Hub 0.9.0). **Built and tested with a made-up port list and a simulated esptool only. Nothing here has run on the reader from the page.** The terminal command `hardware identify` ran once on the owner's reader on 2026-12-17; no real backup has been taken.

## In one paragraph

Since 0.9.0 the page has a panel, **My device**, in the Device section. It is the only place where the Hub reaches the real reader. The owner chooses a port from the list Windows keeps, and the Hub never chooses one for them. They click **Identify** and read the checks and the plan, which opens with a warning that starts with « REAL ». They type the plan's phrase and press Start. The Hub then runs `esptool flash-id` on that port, and nothing else. A **backup** goes the same way. It needs an identify of the same port in the last 15 minutes. It reads the 16 MB twice and compares the two SHA-256, then checks the copy. It keeps one read-only file in the Hub's private folder. Since 0.10.0 (Loop 025, D-072 and D-073, proposed) the panel can also **install a verified firmware** (write at 0x10000, then verify) and **restore a backup** of the same reader (write the 16 MB at 0x0, then verify), only after the owner opened the **write lock** for this launch; see [Writes](#writes-loop-025). Erase and eFuse do not exist anywhere in the Hub. **The writes are tested against the simulated esptool and fake runners only: no write has run on the reader.**

## Who may start a program

```mermaid
flowchart LR
  subgraph page[The page in the browser]
    MD[My device panel]
    BENCH[Bench, backups, installs, rollback rehearsals]
  end
  subgraph hub[Pocket Hub, 127.0.0.1]
    SRV[server.py]
    MYD[mydevice.py]
    FLOW[backup_flow.py]
    OPS[operations.py: plans, phrase, journal]
    EX[esptool_exec.py: EsptoolExecutor]
    SIM[SimulatedEsptool]
    CLI[cli.py: serve, hardware]
    RUN[SubprocessRunner]
  end
  ESP[(esptool on the chosen COM port)]
  MD -->|choose, prepare, start| SRV --> MYD --> OPS
  MYD --> EX
  BENCH --> SRV --> FLOW --> EX
  FLOW --> SIM
  CLI -->|builds and hands in| RUN
  RUN -.->|given to| MYD
  EX -->|runs through the runner it was given| RUN --> ESP
```

What the diagram shows:

- **`cli.py` builds the one runner** that may start a program. It hands that runner to `mydevice.py`, and to the terminal phases of `hardware.py`. `test_the_page_never_reaches_a_real_esptool` keeps `SubprocessRunner` out of every other module.
- **`mydevice.py` imports no way to start a program.** `test_the_page_reaches_the_real_reader_only_through_my_device` checks that it names neither `SubprocessRunner` nor `subprocess`. It also checks that it holds no write, verify, erase or eFuse command, and that `BUILT` is identify and backup only.
- **The page's rehearsals stay simulated.** `backup_flow.py` drives `SimulatedEsptool` only, and never imports `mydevice`.
- **One executor, `EsptoolExecutor`, serves the terminal and the page.** It holds the same five esptool commands and the same backup checks (`dump.check_backup`) for both.

## One action, step by step

```mermaid
sequenceDiagram
  actor Owner
  participant Page
  participant Hub as Pocket Hub
  participant Win as Windows port list
  participant Esp as esptool
  Owner->>Page: chooses COM7 (nothing chosen by default)
  Page->>Hub: POST /api/mydevice/choose {port}
  Hub->>Win: is COM7 listed? 303A:1001?
  Owner->>Page: clicks Identify
  Page->>Hub: POST /api/mydevice/prepare {kind}
  Hub->>Win: listed again
  Hub->>Esp: esptool version (nothing sent to the reader)
  Hub-->>Page: checks, plan, phrase, expiry
  Owner->>Page: reads « REAL: … », types the phrase, Start
  Page->>Hub: POST /api/mydevice/start {plan_id, phrase}
  Hub->>Win: listed again, same device id
  Hub->>Esp: flash-id, then for a backup read-flash twice
  Hub-->>Page: 202 and the job, followed by GET /api/mydevice/jobs/{id} until done
```

What the sequence shows:

- **The port list is read three times:** when the port is chosen, at the checks, and at the start. A reader unplugged in between stops the job before esptool is called (`test_a_reader_unplugged_after_the_plan_stops_before_esptool`).
- **`esptool version` is the only program the checks run.** It sends nothing to the reader.
- **The phrase is the terminal's:** `identify usb-com7 1a2b` or `backup usb-com7 1a2b`. One plan runs once and expires after 5 minutes.

## States of the panel

```mermaid
stateDiagram-v2
  [*] --> Off: no runner (serve --no-hardware), not Windows, --no-usb
  [*] --> NoPort: on, no port chosen
  NoPort --> Chosen: owner chooses a listed port
  Chosen --> NoPort: Forget
  Chosen --> Planned: Identify or Back up, all checks pass
  Planned --> Chosen: Cancel, or the plan expires
  Planned --> Running: phrase typed, Start
  Running --> Chosen: done or failed; result, record, journal
  Off --> [*]
```

What the states mean:

- **Off is said in words**, with the reason (« Real actions are off… », « Windows's port list is needed »).
- **While a job runs** the port cannot be changed, no other job can start, and the strip at the top turns to ink and says « REAL — a real action is running on your reader on COM7 ».
- **Back up is offered only once the chosen port was identified in the last 15 minutes.** Back up is greyed out until then, and the hint under the buttons says why.

## Simulation and Real, told apart

| Where | Simulation | Real |
|---|---|---|
| The strip | checkerboard, « SIMULATION »; since 0.9.0 « Only « My device » reaches your real reader, on your click » | ink background, « REAL », the port, « do not unplug the reader » |
| The panel | the bench, backups, installs: tag « Simulated », checkerboard shadow | My device: solid tag « Real · your reader », thick frame |
| A plan's warning | none | starts with « REAL: » / « RÉEL : » |
| A record | `simulated: true`, in `<data>/simulated/backups` | `real: true`, in `<data>/backups` |
| The API | `/api/backup/*`, `/api/update/*`, `/api/rollback/*`, `/api/jobs/*` | `/api/mydevice/*` only; every job and record says `real: true` |
| The status | `device_source: simulated` | `hardware_actions: on_request`, `my_device: on` |

No colour carries the difference: the brand is ink on paper, and the CSS test keeps it so.

## API

All under the launch key, with the `Origin` and JSON checks of every other call.

| Call | Body | Answer |
|---|---|---|
| `GET /api/mydevice` | | state (`on`, `off`, `no_port_list`), ports, chosen, identified_at, running job, records, journal (last 20), chain_ok |
| `POST /api/mydevice/choose` | `{port}` | the view; `port_not_listed` 409, `job_running` 409 |
| `POST /api/mydevice/forget` | `{}` | the view |
| `POST /api/mydevice/prepare` | `{kind, tag?, backup?}`: `identify`, `backup`, `flash_app` (with `tag`, a verified release) or `restore` (with `backup`, a record's file name) | checks, and when all pass a plan with its phrase; any other kind is `unknown_operation` |
| `POST /api/mydevice/writes/open` | `{sentence}`: « write to my reader » or « écrire sur ma liseuse » (case and spaces ignored) | the view with `writes_open: true`; `wrong_sentence` 409 |
| `POST /api/mydevice/writes/close` | `{}` | the view with `writes_open: false` |
| `POST /api/mydevice/start` | `{plan_id, phrase}` | 202 and the job |
| `GET /api/mydevice/jobs/{id}` | | the job: stages, result, record (file name, SHA-256, checks; no path) |

`hardware_off` (404) answers every call when the panel is off.

## What a backup keeps

- **The folder is `<data>/backups`.** On Windows that is `%LOCALAPPDATA%\PocketHub\backups`, created private. The same folder serves the terminal command.
- **What is kept:** `x4pro-<stamp>.bin` (16,777,216 bytes) and its record `x4pro-<stamp>.json` (SHA-256, flash id, checks, time), both read-only, never overwritten.
- **Two reads that differ:** both are kept, read-only, for a look; nothing else is done.
- **A read that does not finish** keeps no file.
- **The journal** goes to `<data>/journal.jsonl`, each line marked `real: true`. It holds events, codes and short details, never esptool's output: that carries the chip's MAC address.
- **None of it is in the repository or the page.** A backup holds the Wi-Fi settings and secrets in NVS: share it with no one.

## Writes (Loop 025)

Two writes exist, and nothing else writes: **install** (`flash_app`) and **restore**. Both are tested against the simulated esptool and fake runners only. **No write has run on the reader.**

### The write lock (D-072, proposed)

- **Closed at every launch.** A Hub that starts has `writes_open = false`; nothing in the configuration or the terminal opens it.
- **Opened in the page** by typing « write to my reader » (or « écrire sur ma liseuse »). A wrong sentence is refused and journalled. Opening and closing are journal events.
- **Checked twice:** as the first check of every write plan, and again when the job starts. A lock closed between the plan and the start stops the job before esptool runs (`writes_locked`).
- **Why a lock on top of the phrase:** a Hub left running for days should not be one phrase away from a write. The lock is the owner saying « today I write », and the phrase is « this exact write ».

### Checks of a write

| Check | Install | Restore |
|---|---|---|
| `writes_open` · the lock is open | ✓ | ✓ |
| `port_chosen`, `port_listed` · the owner's port, listed now as a likely X4 Pro | ✓ | ✓ |
| `identified` · an identify of this port in the last 15 minutes | ✓ | ✓ |
| `release` · the firmware is a release verified on this computer (`Catalogue`) | ✓ | |
| `backup` · a real backup from this Hub, under 24 h, read-only, passing `check_backup` | the newest of this reader | the one chosen |
| `same_reader` · the backup's reader reference equals the identified reader's | ✓ | ✓ |
| `esptool` · esptool answers, without opening the port | ✓ | ✓ |
| `no_job` · no other real job | ✓ | ✓ |

A plan carries `backup_sha256` and `backup_taken_at`, so `OperationsService` refuses it if the backup is older than 24 h. A restore plan's image is the backup itself, exactly 16,777,216 bytes.

### What runs

- **Install:** `flash-id` (the reader must still be the identified one), `write-flash 0x10000 <image>` (esptool must print « Hash of data verified »), `verify-flash 0x10000 <image>` (« digest matched »), then the reader restarts. The image's SHA-256 is computed again just before the write.
- **Restore:** the executor accepts it only when built with `allow_restore` (from « My device », never from the terminal). It finds the record by the image's SHA-256, refuses a backup that is writable again, runs `check_backup` and the SHA-256 again, then `flash-id` and compares the reader reference (`hmac.compare_digest`). Then `write-flash 0x0 <backup>` and `verify-flash 0x0 <backup>`.
- **What a failure says:** each code has its sentence in the page (`other_reader`, `backup_not_protected`, `write_failed`, `verify_failed`…). After a failed write the page says « do not unplug the reader; restore the backup ».
- **Never:** `erase-flash`, `erase-region`, eFuse, `--force`, a write at another offset. `tests/test_safety.py` holds the list.

### The same reader, without its MAC (D-073, proposed)

`esptool flash-id` prints the chip's MAC. The Hub never keeps it. `reader_ref.py` computes HMAC-SHA-256 of the MAC with a 32-byte random key made once in `<data>/reader-key` (0600). The backup record keeps only that keyed hash (`reader_ref`). The page gets `reader_known` and `this_reader` (true/false), never the hash. Without the key file the hash says nothing about the MAC; deleting the key makes every old backup unrestorable (`same_reader` fails), which is the safe side. A backup taken before Loop 025 has no reference and cannot be restored from the page.

## Open questions

- **Same reader:** D-073 (proposed) keeps a keyed hash of the MAC in the record, the key on this computer only. It is a hardware identifier in another form: the owner decides.
- **Rollback (D-069)** stays open: the restore path exists but has never run, and the owner has not said when it may.
- **Default on:** real actions are on by default on Windows (`serve --no-hardware` turns them off). The other way round is safer but needs a terminal option; D-070 asks the owner.
- **No terminal at all:** starting the Hub still needs one command; a launcher that opens the browser is D-071, proposed.
- **A started backup cannot be cancelled** from the page; unplugging stops it and keeps no file. Is that enough?
