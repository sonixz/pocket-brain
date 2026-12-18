"""« My device »: the owner's real reader, from the page, on the owner's click (Loop 024, D-070).

What the page can do here, and nothing more:

- **choose a port** from Windows's read-only list (usb.py). Nothing is chosen for the owner, even when
  one port is the only « possibly your X4 Pro »;
- **identify** the reader on that port: ``flash-id``, then it restarts;
- **back it up**: ``flash-id``, ``read-flash 0x0 16MB`` twice, the two SHA-256 compared, the backup
  checked (dump.py), one file kept read-only in the private folder ``<data>/backups``.

Each action is the same path as the terminal command ``hardware`` (hardware.py): the same plan rules
and phrase (operations.py), the same executor and esptool commands (esptool_exec.py). On top of it:
the page shows the checks, the plan and its phrase; the action starts only when the owner typed the
phrase and pressed Start; one job runs at a time; a backup needs a successful identify of the same
port in the last 15 minutes.

Not built here, refused with ``not_built`` (Loop 025, see docs/hub-hardware.md): ``restore`` and
``flash_app``. Erase and eFuse operations do not exist anywhere in the Hub.

This module never starts a program itself: it is handed a factory for the runner (cli.py gives the
one that starts esptool; tests give a fake). Without a factory, or without the read-only port list,
it is off and the page offers no real action.

What the page receives: ports (name, USB ids, what they may be), records (file name, size, SHA-256,
checks), journal entries and job states. Never a file's bytes, never a full path, never esptool's
output (it carries the chip's MAC address).
"""

from __future__ import annotations

import hashlib
import json
import re
import shutil
import threading
import time
from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Protocol

from .devices import Device
from .esptool_exec import EsptoolExecutor, Runner
from .hardware import real_device
from .operations import (
    FLASH_SIZE,
    ExecutionResult,
    Journal,
    OperationRequest,
    OperationsService,
    Plan,
    Refused,
)

BUILT = ("identify", "backup")
LATER = ("flash_app", "restore")  # Loop 025: named here so the page and the API can say so
STAGES = {"identify": ("flash_id",), "backup": ("flash_id", "read_1", "read_2", "checks")}
CHECK_IDS = {
    "identify": ("port_chosen", "port_listed", "esptool", "no_job"),
    "backup": (
        "port_chosen",
        "port_listed",
        "identified",
        "esptool",
        "folder_ready",
        "free_space",
        "no_job",
    ),
}
DONE = frozenset({"identified", "backed_up"})
KEPT = frozenset({"backed_up", "backup_check_failed", "reads_differ"})
IDENTIFY_FRESH_S = 15 * 60
NEEDED_BYTES = 3 * FLASH_SIZE  # two reads, and room to spare
JOURNAL_FILE = "journal.jsonl"  # shared with the terminal command (hardware.py)
FOLDER_WORDS = "the Hub's real backups folder (PocketHub\\backups in your local app data on Windows)"
_PORT = re.compile(r"^COM[1-9][0-9]{0,2}$")


class PortLister(Protocol):
    """What this module needs of usb.UsbLister."""

    @property
    def state(self) -> str: ...

    def listing(self) -> dict[str, Any]: ...


class ChosenPort:
    """The source the plans see: the one port the owner chose, read again from Windows every time."""

    def __init__(self, usb: PortLister) -> None:
        self._usb = usb
        self.port: str | None = None

    def current(self) -> Device | None:
        return real_device(self.port, self._usb.listing()) if self.port else None

    def find(self, device_id: str) -> Device | None:
        device = self.current()
        return device if device is not None and device.id == device_id else None


@dataclass
class RealJob:
    id: str
    plan_id: str
    kind: str
    port: str
    started_at: int
    state: str = "running"  # running, done, failed
    stages: dict[str, str] = field(default_factory=dict)
    finished_at: int | None = None
    result: dict[str, Any] | None = None

    def __post_init__(self) -> None:
        if not self.stages:
            self.stages = dict.fromkeys(STAGES[self.kind], "waiting")

    def to_json(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "kind": self.kind,
            "plan_id": self.plan_id,
            "port": self.port,
            "real": True,
            "simulated": False,
            "state": self.state,
            "stages": [{"id": k, "state": v} for k, v in self.stages.items()],
            "started_at": self.started_at,
            "finished_at": self.finished_at,
            "result": self.result,
        }


class MyDevice:
    """The owner's real reader. One job at a time; every event in its own journal, kept on disk."""

    def __init__(
        self,
        usb: PortLister,
        data_dir: Path,
        runner_factory: Callable[[], Runner] | None,
        esptool: Sequence[str] = ("esptool",),
        clock: Callable[[], float] = time.time,
        free_bytes: Callable[[Path], int] | None = None,
    ) -> None:
        self.usb = usb
        self.data_dir = data_dir
        self.folder = data_dir / "backups"
        self.runner_factory = runner_factory
        self.esptool = tuple(esptool)
        self.clock = clock
        self.free_bytes = free_bytes or (lambda p: shutil.disk_usage(p).free)
        self.journal = Journal()
        self.chosen = ChosenPort(usb)
        self.ops = OperationsService(source=self.chosen, executor=self, clock=clock, journal=self.journal)
        self._identified: dict[str, int] = {}
        self._kinds: dict[str, str] = {}
        self._jobs: dict[str, RealJob] = {}
        self._running: RealJob | None = None
        self._written = 0
        self._lock = threading.Lock()

    # --- on or off ------------------------------------------------------------------------------

    @property
    def state(self) -> str:
        """``on`` when the page may offer real actions; otherwise why not."""
        if self.runner_factory is None:
            return "off"
        return "on" if self.usb.state == "read-only" else "no_port_list"

    def _need_on(self) -> None:
        if self.state != "on":
            raise Refused(
                "hardware_off", "Real actions are off in this Hub: the page offers simulation only."
            )

    # --- the port -------------------------------------------------------------------------------

    def ports(self) -> list[dict[str, Any]]:
        if self.state != "on":
            return []
        listed = self.usb.listing().get("ports", [])
        return [
            {**p, "choosable": p.get("identification") == "possible_x4pro"}
            for p in listed
            if isinstance(p, dict) and _PORT.fullmatch(str(p.get("port", "")))
        ]

    def choose(self, port: str) -> dict[str, Any]:
        self._need_on()
        port = port.upper()
        if not _PORT.fullmatch(port):
            raise Refused("bad_request", "A port is COM1 to COM999.")
        if port not in {p["port"] for p in self.ports()}:
            raise Refused("port_not_listed", f"{port} is not in Windows's list right now. Look again.")
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A real job is running: wait for it to finish.")
            self.chosen.port = port
        self._note("chosen", "", "ok", port)
        return self.view()

    def forget(self) -> dict[str, Any]:
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A real job is running: wait for it to finish.")
            before, self.chosen.port = self.chosen.port, None
        if before:
            self._note("forgotten", "", "ok", before)
        return self.view()

    # --- checks and plan ------------------------------------------------------------------------

    def prechecks(self, kind: str) -> list[dict[str, Any]]:
        checks: list[dict[str, Any]] = []

        def check(check_id: str, ok: bool, found: str) -> None:
            checks.append({"id": check_id, "ok": bool(ok), "found": found})

        port = self.chosen.port
        check("port_chosen", port is not None, port or "none chosen")
        device = self.chosen.current()
        check(
            "port_listed",
            device is not None,
            "possibly your X4 Pro (303A:1001)" if device else "not listed as possibly an X4 Pro",
        )
        if kind == "backup":
            at = self._identified.get(port or "", 0)
            age = self.clock() - at
            fresh = at > 0 and 0 <= age <= IDENTIFY_FRESH_S
            check(
                "identified",
                fresh,
                f"{int(age // 60)} min ago, limit {IDENTIFY_FRESH_S // 60} min" if at else "not yet",
            )
        version = self._runner().run([*self.esptool, "version"], 60)
        check("esptool", version.code == 0, "answers" if version.code == 0 else "not found")
        if kind == "backup":
            ready, why = self._folder_ready()
            check("folder_ready", ready, why)
            free = self.free_bytes(self._existing_parent())
            check(
                "free_space",
                free >= NEEDED_BYTES,
                f"{free // (1024 * 1024)} MB free, {NEEDED_BYTES // (1024 * 1024)} MB needed",
            )
        with self._lock:
            busy = self._running is not None
        check("no_job", not busy, "a real job is running" if busy else "none running")
        return checks

    def prepare(self, kind: str) -> dict[str, Any]:
        """The checks and, when all pass, a plan to confirm with its phrase."""
        self._need_on()
        if kind in LATER:
            raise Refused(
                "not_built",
                "Restore and firmware install on the real reader are not built yet (Loop 025). "
                "Nothing was planned.",
            )
        if kind not in BUILT:
            raise Refused("unknown_operation", "Only identify and backup are offered here.")
        checks = self.prechecks(kind)
        answer: dict[str, Any] = {
            "kind": kind,
            "checks": checks,
            "ready": all(c["ok"] for c in checks),
            "real": True,
            "port": self.chosen.port,
        }
        if not answer["ready"]:
            failed = ",".join(c["id"] for c in checks if not c["ok"])
            self._note("refused", "", f"{kind}_prechecks", failed)
            return answer
        device = self.chosen.current()
        if device is None:  # unplugged between the check and now
            raise Refused("no_device", "The reader is no longer listed on this port. Nothing was planned.")
        plan, expires_at = self.ops.plan(OperationRequest.from_json({"kind": kind, "device_id": device.id}))
        self._persist()
        with self._lock:
            self._kinds[plan.id] = kind
        answer["plan"] = plan.to_json()
        answer["expires_at"] = int(expires_at)
        return answer

    # --- the job --------------------------------------------------------------------------------

    def start(self, plan_id: str, phrase: str) -> RealJob:
        self._need_on()
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A real job is already running: wait for it to finish.")
        try:
            self.ops.confirm(plan_id, phrase)
        finally:
            self._persist()
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A real job is already running: wait for it to finish.")
            kind = self._kinds.get(plan_id, "")
            if kind not in BUILT:
                raise Refused("unknown_plan", "No such plan here: make a new one.")
            now = int(self.clock())
            job = RealJob(
                id=hashlib.sha256(f"real{plan_id}{now}".encode()).hexdigest()[:16],
                plan_id=plan_id,
                kind=kind,
                port=self.chosen.port or "",
                started_at=now,
            )
            self._jobs[job.id] = job
            self._running = job
        threading.Thread(target=self._work, args=(job,), daemon=True, name=f"real-{kind}-{job.id}").start()
        return job

    def _work(self, job: RealJob) -> None:
        try:
            result = self.ops.execute(job.plan_id)
            payload: dict[str, Any] = result.to_json()
        except Refused as err:
            payload = {"executed": False, "code": err.code, "message": err.message, "would_run": []}
        except Exception as err:  # a job must always end, and say why
            payload = {
                "executed": False,
                "code": "internal_error",
                "message": f"An unexpected error stopped the job ({type(err).__name__}).",
                "would_run": [],
            }
        if job.kind == "identify" and payload["code"] == "identified":
            with self._lock:
                self._identified[job.port] = int(self.clock())
        record = self._latest_record() if job.kind == "backup" and payload["code"] in KEPT else None
        with self._lock:
            if record is not None:
                payload["record"] = record
                payload["folder"] = FOLDER_WORDS
            for stage, value in job.stages.items():
                if value == "running":
                    job.stages[stage] = "done" if payload["code"] in DONE else "failed"
            job.result = payload
            job.state = "done" if payload["code"] in DONE else "failed"
            job.finished_at = int(self.clock())
            self._running = None
        self._persist()

    def run(self, plan: Plan) -> ExecutionResult:
        """Called by OperationsService.execute once the plan is confirmed and checked again."""
        with self._lock:
            job = self._running
        kind = plan.request.kind
        if job is None or kind not in BUILT:
            # flash_app and restore can never reach the executor from here (Loop 025).
            return ExecutionResult(False, "not_built", "Only identify and backup run from the page.", ())
        executor = EsptoolExecutor(
            self._runner(), self.esptool, job.port, self.data_dir, lambda _sha: None, self.clock
        )
        order = iter(STAGES[kind])

        def on_step(_name: str) -> None:
            with self._lock:
                for stage, value in job.stages.items():
                    if value == "running":
                        job.stages[stage] = "done"
                stage = next(order, "")
                if stage:
                    job.stages[stage] = "running"

        executor.on_step = on_step
        result = executor.run(plan)
        if kind == "backup" and result.code in KEPT:
            with self._lock:
                job.stages.update(flash_id="done", read_1="done", read_2="done")
                job.stages["checks"] = "done" if result.code == "backed_up" else "failed"
        return result

    def job(self, job_id: str) -> RealJob:
        with self._lock:
            job = self._jobs.get(job_id)
        if job is None:
            raise Refused("unknown_job", "No such real job.")
        return job

    def job_json(self, job_id: str) -> dict[str, Any]:
        job = self.job(job_id)
        with self._lock:
            return job.to_json()

    # --- what is kept ---------------------------------------------------------------------------

    def records(self) -> list[dict[str, Any]]:
        out = []
        for path in sorted(self.folder.glob("x4pro-*.json"), reverse=True) if self.folder.is_dir() else []:
            try:
                record = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            kept = self.folder / str(record.get("file", ""))
            out.append(
                {
                    "file": record.get("file"),
                    "sha256": record.get("sha256"),
                    "bytes": record.get("bytes"),
                    "taken_at": record.get("taken_at"),
                    "ok": record.get("ok"),
                    "checks": record.get("checks", []),
                    "present": kept.is_file(),
                    "read_only": kept.is_file() and not bool(kept.stat().st_mode & 0o222),
                    "real": True,
                }
            )
        return out

    def _latest_record(self) -> dict[str, Any] | None:
        records = self.records()
        return records[0] if records else None

    def view(self) -> dict[str, Any]:
        """What the « My device » panel shows."""
        port = self.chosen.port
        with self._lock:
            running = self._running.to_json() if self._running else None
            identified = self._identified.get(port or "")
        entries = self.journal.entries()
        return {
            "state": self.state,
            "real": True,
            "ports": self.ports(),
            "chosen": port,
            "listed": self.chosen.current() is not None,
            "identified_at": identified,
            "identify_fresh_s": IDENTIFY_FRESH_S,
            "running": running,
            "records": self.records() if self.state == "on" else [],
            "folder": FOLDER_WORDS,
            "built": list(BUILT),
            "later": list(LATER),
            "journal": entries[-20:],
            "chain_ok": self.journal.verify(entries),
        }

    # --- files and journal ----------------------------------------------------------------------

    def _runner(self) -> Runner:
        if self.runner_factory is None:
            raise Refused("hardware_off", "Real actions are off in this Hub.")
        return self.runner_factory()

    def _existing_parent(self) -> Path:
        path = self.folder
        while not path.exists() and path != path.parent:
            path = path.parent
        return path

    def _folder_ready(self) -> tuple[bool, str]:
        try:
            self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            probe = self.folder / f".probe-{threading.get_ident()}"
            probe.write_bytes(b"")
            probe.unlink()
        except OSError as err:
            return False, f"not writable: {err.strerror or err}"
        return True, "backups, private"

    def _note(self, event: str, plan_id: str, code: str, detail: str) -> None:
        self.journal.append(self.clock(), event, plan_id, code, detail)
        self._persist()

    def _persist(self) -> None:
        """Adds the journal's new entries to the Hub's journal file, which the terminal command shares."""
        entries = self.journal.entries()
        with self._lock:
            new, self._written = entries[self._written :], len(entries)
        if not new:
            return
        try:
            self.data_dir.mkdir(parents=True, exist_ok=True)
            with (self.data_dir / JOURNAL_FILE).open("a", encoding="utf-8") as handle:
                for entry in new:
                    handle.write(json.dumps({**entry, "real": True}, sort_keys=True) + "\n")
        except OSError:
            pass  # the journal in memory stays whole; the page shows it
