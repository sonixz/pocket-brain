# Pocket Hub

The Desktop Hub of Pocket Brain: a page on your own computer (Windows or Linux) to see the reader and, in later versions, to back it up, restore it and install a firmware on it with your confirmation at every step.

**This version (0.1.0, Loop 013) never touches a device.** The devices are simulated, and the only way to "run" an operation is a dry run that lists the steps it would take.

## Run it

Needs Python 3.10 or newer and nothing else (standard library only).

```sh
cd hub
python -m pocket_hub serve
```

The terminal prints one address, `http://127.0.0.1:8780/?t=…`. Open it: the page sets a session cookie and drops the key from the address. The key changes at every launch. Do not share it.

Options: `--port 0` picks any free port, `--scenario none|x4pro|download|two|busy` sets the simulated devices at start. From the repository root, `make hub` does the same as the command above.

## Test it

```sh
make hub-test           # unit, HTTP and safety tests (43)
make hub-lint           # ruff + mypy --strict (pip install ruff==0.8.6 mypy==1.14.1)
make hub-format-check
```

On Windows, without make: `cd hub` then `python -m unittest discover -s tests -t .`.

## What the simulated devices do not do

The device list is a simulation, chosen in the page or with `--scenario`. In this version:

- **It never looks at USB.** Plugging or unplugging the reader changes nothing on the page; a real reader is never listed, and no port (COM or `/dev/tty…`) is opened or even enumerated.
- **The values are fixed.** Port names `SIM1` and `SIM2`, the USB ids `303A:1001` every ESP32-S3 reports, « Pocket Brain RC5 (0.6.0) » as firmware: none is read from a device. There is no serial number, chip revision, MAC address or flash content.
- **Modes do not change by themselves.** A simulated reader does not reboot into download mode, time out or disconnect; only a scenario change does that.
- **Nothing is read or written.** A backup plan produces no file; the image and backup digests you type are only checked for their form (64 hex digits) and the backup's age; no file is opened.
- **The journal lives in memory** and is gone when the Hub stops.
- **Run is always a dry run**, whatever the scenario.

## What it guarantees

| Rule | Where it is enforced | Test |
|---|---|---|
| Listens on 127.0.0.1 only; no option to change it | `server.HOST`, the only bind address | `test_listens_on_loopback_only`, `test_bind_address_is_the_loopback_constant`, `test_no_wildcard_address` |
| A new random key at every launch; every API call needs it | cookie (HttpOnly, SameSite=Strict) or `Authorization: Bearer` | `test_api_needs_token`, `test_token_is_random_per_launch` |
| Other sites cannot drive it | `Host` check (421), `Origin` check (403), JSON only (415), strict CSP | `test_wrong_host_is_421`, `test_cross_origin_post_refused` |
| No way to reach hardware or run a program | no `subprocess`, `serial`, `esptool`, `ctypes`… import; one executor, the dry run | `test_no_forbidden_import`, `test_only_dry_run_executor` |
| Erase and eFuse operations do not exist | `operations.KINDS` = backup, restore, flash_app | `test_refusals`, `test_erase_cannot_be_planned` |
| A write needs a fresh backup of the same device | `backup_sha256` and a backup less than 24 h old, checked again at the last moment | `test_refusals`, `test_backup_aged_between_plan_and_execution` |
| Same inputs, same plan; a typed phrase to confirm | plan id = SHA-256 of its canonical JSON; phrase `<verb> <device> <4 hex>`; 5-minute expiry; single use | `test_same_inputs_same_plan`, `test_execute_needs_exact_phrase` |
| Every decision is kept | hash-chained journal; any change breaks the chain | `test_every_refusal_is_journaled_and_chain_verifies`, `test_tampered_journal_fails_verification` |
| No key in the page | the page holds no secret and never reads cookies | `test_frontend_holds_no_key` |

## Layout

```
hub/
  pocket_hub/
    cli.py          python -m pocket_hub serve
    server.py       the local HTTP server and its defences
    devices.py      device sources (simulated only, for now)
    operations.py   plans, confirmation, journal, executors (dry run only)
    web/            the page: index.html, app.js, style.css (no external request)
  tests/            unittest: operations, server over real HTTP, static safety
```

The design, its limits and what comes next are in [ARCHITECTURE.md](../ARCHITECTURE.md#desktop-hub-pocket-hub) and decisions D-034 and D-035 in [DECISIONS.md](../DECISIONS.md).
