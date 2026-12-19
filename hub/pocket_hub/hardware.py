"""`python -m pocket_hub hardware`: one phase of the approved procedure on a real reader (D-063, D-064).

One run of this command is one phase, and one phase is one plan:

1. The port must be in Windows's read-only list as « possibly your X4 Pro » (303A:1001).
2. esptool must answer ``version`` (it opens no port).
3. The Hub builds the plan from the same rules as the page (operations.py), prints every step, and
   asks for the plan's phrase. Anything else typed stops here, and nothing reaches the reader.
4. The executor runs the steps and stops at the first doubt; every event goes to the journal file in
   the Hub's data folder.

Phases: ``identify`` (flash-id), ``backup`` (read twice, compare, check), ``flash <tag>`` (write a
verified release at 0x10000 after a fresh backup taken by this Hub). Restore and erase do not exist
here.
"""

from __future__ import annotations

import json
import sys
import time
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from .devices import Device
from .esptool_exec import EsptoolExecutor, Runner
from .operations import BACKUP_MAX_AGE_S, OperationRequest, OperationsService, Refused
from .reader_ref import ReaderRef
from .releases import Catalogue
from .usb import UsbLister

PHASES = ("identify", "backup", "flash")


@dataclass
class OnePort:
    """The single real device a hardware run may plan for."""

    device: Device

    def find(self, device_id: str) -> Device | None:
        return self.device if device_id == self.device.id else None


def real_device(port: str, listing: dict[str, Any]) -> Device | None:
    """The reader on `port`, if Windows lists it there as possibly an X4 Pro. Nothing is opened."""
    for entry in listing.get("ports", []):
        if (
            str(entry.get("port", "")).upper() == port.upper()
            and entry.get("identification") == "possible_x4pro"
        ):
            return Device(
                id=f"usb-{port.lower()}",
                label="the real X4 Pro",
                chip="ESP32-S3",
                flash_size="16MB",
                mode="app",
                port=port.upper(),
                vid=str(entry.get("vid", "")),
                pid=str(entry.get("pid", "")),
                firmware="not read",
            )
    return None


def latest_backup(backups: Path, now: float) -> dict[str, Any] | None:
    """The newest backup this Hub took, if it passed its checks and is less than 24 hours old."""
    records = []
    for path in sorted(backups.glob("x4pro-*.json")) if backups.is_dir() else []:
        record = json.loads(path.read_text(encoding="utf-8"))
        if record.get("ok") and 0 <= now - int(record.get("taken_at", 0)) <= BACKUP_MAX_AGE_S:
            records.append(record)
    return max(records, key=lambda r: int(r["taken_at"])) if records else None


ASCII = str.maketrans({"«": '"', "»": '"', "…": "...", "→": "->", "\u00a0": " ", "\u202f": " "})


def terminal(text: str) -> None:
    """Prints in plain ASCII punctuation: a Windows console in a French locale garbles « » and …"""
    print(text.replace("« ", "«").replace(" »", "»").translate(ASCII))


def run_phase(
    phase: str,
    tag: str,
    port: str,
    data_dir: Path,
    usb: UsbLister,
    runner: Runner,
    esptool: Sequence[str],
    ask: Callable[[str], str] = input,
    say: Callable[[str], None] = terminal,
    clock: Callable[[], float] = time.time,
) -> int:
    if phase not in PHASES:
        say(f"pocket-hub: no phase {phase!r}; phases: {', '.join(PHASES)}.")
        return 2
    device = real_device(port, usb.listing())
    if device is None:
        say(
            f'pocket-hub: {port} is not listed as "possibly your X4 Pro" (303A:1001). '
            "Plug the reader in, check Device in the page, and name its port. Nothing was opened."
        )
        return 2
    catalogue = Catalogue(None, data_dir)

    def image_for(sha256: str) -> Path | None:
        found = catalogue.find_image(sha256)
        return catalogue.folder / str(found["tag"]) / "firmware.bin" if found else None

    # Backups taken here say which reader they came from (D-073), so « My device » can restore them.
    executor = EsptoolExecutor(
        runner, esptool, device.port, data_dir, image_for, clock, reader_ref=ReaderRef(data_dir).of
    )
    probe = executor.version()
    if probe.code != 0:
        say(
            "pocket-hub: esptool does not answer. On Windows: py -m pip install esptool==5.3.0, "
            "then try again. Nothing was opened."
        )
        return 2

    request: dict[str, Any] = {"kind": {"flash": "flash_app"}.get(phase, phase), "device_id": device.id}
    if phase == "flash":
        release = next((r for r in catalogue.local() if r.get("tag") == tag and r.get("compatible")), None)
        if release is None:
            say(f"pocket-hub: no verified release {tag!r} on this computer: download or import it first.")
            return 2
        backup = latest_backup(data_dir / "backups", clock())
        if backup is None:
            say(
                "pocket-hub: no backup of this reader less than 24 hours old, taken by this Hub: "
                "run the backup phase first."
            )
            return 2
        request.update(
            image_sha256=release["image_sha256"],
            image_size=release["image_bytes"],
            backup_sha256=backup["sha256"],
            backup_taken_at=int(backup["taken_at"]),
        )

    ops = OperationsService(source=OnePort(device), executor=executor, clock=clock)
    journal = data_dir / "journal.jsonl"
    try:
        plan, _ = ops.plan(OperationRequest.from_json(request))
        say(f"Plan {plan.id[:12]}… for {device.label}:")
        for number, step in enumerate(plan.steps, start=1):
            say(f"  {number}. {step}")
        say("This touches the real reader. Type the phrase exactly to go on, anything else stops:")
        say(f"  {plan.phrase}")
        typed = ask("> ")
        ops.confirm(plan.id, typed.strip())
        result = ops.execute(plan.id)
    except Refused as err:
        say(f"pocket-hub: refused ({err.code}): {err.message}")
        _keep(journal, ops)
        return 1
    except (EOFError, KeyboardInterrupt):
        say("pocket-hub: stopped before anything ran.")
        _keep(journal, ops)
        return 1
    _keep(journal, ops)
    finished = result.code in {"identified", "backed_up", "flashed"}
    say(f"{'Done' if finished else 'Stopped'} ({result.code}): {result.message}")
    say(f"Steps that ran: {', '.join(result.would_run) or 'none'}.")
    return 0 if finished else 1


def _keep(journal: Path, ops: OperationsService) -> None:
    journal.parent.mkdir(parents=True, exist_ok=True)
    with journal.open("a", encoding="utf-8") as handle:
        for entry in ops.journal.entries():
            handle.write(json.dumps(entry, sort_keys=True) + "\n")


def default_esptool() -> list[str]:
    return [sys.executable, "-m", "esptool"]
