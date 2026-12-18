"""The page's backup workflow: prechecks, plan, phrase, a job with progress, protected files (Loop 020).

The workflow is the real one: the same plan and phrase rules (operations.py), the same executor and
the same backup checks (esptool_exec.py, dump.py) the terminal command uses. Only two parts are
simulated, and in this version they cannot be swapped from the page:

- the reader comes from the simulated bench (devices.py);
- esptool is ``SimulatedEsptool``: it starts no program and opens no port. It answers like
  esptool 5.3.0 from a made-up 16 MB flash, and can be told to fail in five ways so that every error
  the page must handle can be seen.

Simulated backups go to their own folder, ``<data>/simulated/backups``, never to ``<data>/backups``
where real ones go: a simulated file can never be named by a real write.

Protected output files:

- each folder is made private (0700 where the system has such modes);
- file names come from the clock, never from the page, and an existing file is never overwritten;
- a kept backup and its record are made read-only;
- an unfinished read leaves no file;
- the page receives records (name, size, SHA-256, checks), never a file's bytes or its full path.
"""

from __future__ import annotations

import hashlib
import json
import shutil
import struct
import threading
import time
import zlib
from collections.abc import Callable, Iterator, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from .devices import Device, SimulatedSource
from .esptool_exec import EsptoolExecutor, RunResult
from .firmware import APP_DESC_MAGIC
from .operations import (
    FLASH_SIZE,
    ExecutionResult,
    Journal,
    OperationRequest,
    OperationsService,
    Plan,
    Refused,
)

OUTCOMES = ("works", "unplugged", "reads_differ", "wrong_flash", "boots_app1")
STAGES = ("flash_id", "read_1", "read_2", "checks")
KEPT = frozenset({"backed_up", "backup_check_failed"})  # the codes after which a backup file is kept
NEEDED_BYTES = 3 * FLASH_SIZE  # two reads, and room to spare
CHECK_IDS = (
    "reader_found",
    "port_free",
    "reader_is_x4pro",
    "esptool",
    "folder_ready",
    "free_space",
    "no_job",
)
SIM_VERSION = "simulated esptool 5.3.0 (no program, no port)"
_FLASH_ID = "Manufacturer: 0b\nDevice: 4018\nDetected flash size: {size}\n"


def made_up_flash(boot: int = 0) -> bytes:
    """16 MB shaped like an X4 Pro's: partition table with MD5, otadata selecting app0 or app1, an app."""
    data = bytearray(b"\xff" * FLASH_SIZE)
    entries = (
        ("nvs", 1, 2, 0x9000, 0x5000),
        ("otadata", 1, 0, 0xE000, 0x2000),
        ("app0", 0, 0x10, 0x10000, 0x640000),
        ("app1", 0, 0x11, 0x650000, 0x640000),
    )
    table = b"".join(
        b"\xaa\x50" + struct.pack("<BBII", t, s, o, z) + name.encode().ljust(16, b"\0") + bytes(4)
        for name, t, s, o, z in entries
    )
    table += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(table).digest()  # noqa: S324 (the format's MD5)
    data[0x8000 : 0x8000 + len(table)] = table
    entry = struct.pack("<I", 1 + boot) + b"\xff" * 20 + struct.pack("<I", 2)
    entry += struct.pack("<I", zlib.crc32(entry[:4], 0xFFFFFFFF))
    data[0xE000 : 0xE000 + 32] = entry
    head = bytearray(24)
    head[0], head[1] = 0xE9, 3
    head[12:14] = struct.pack("<H", 9)  # ESP32-S3
    desc = bytearray(256)
    desc[0:4] = struct.pack("<I", APP_DESC_MAGIC)
    desc[16:30] = b"simulated-rc5\0"
    app = bytes(head) + bytes(8) + bytes(desc)
    data[0x10000 : 0x10000 + len(app)] = app
    return bytes(data)


class SimulatedEsptool:
    """A Runner that answers like esptool 5.3.0. No program is started and no port is opened."""

    def __init__(self, outcome: str = "works", read_s: float = 0.0) -> None:
        if outcome not in OUTCOMES:
            raise ValueError(outcome)
        self.outcome = outcome
        self.read_s = read_s
        self.reads = 0

    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult:
        if argv[-1] == "version":
            return RunResult(0, SIM_VERSION)
        command = next((a for a in argv if a in {"flash-id", "read-flash"}), "")
        if command == "flash-id":
            size = "4MB" if self.outcome == "wrong_flash" else "16MB"
            return RunResult(0, _FLASH_ID.format(size=size))
        if command == "read-flash":
            self.reads += 1
            time.sleep(self.read_s)
            target = Path(argv[-1])
            if self.outcome == "unplugged" and self.reads == 2:
                target.write_bytes(b"\xff" * 4096)  # esptool leaves a partial file behind
                return RunResult(2, "A serial exception error occurred: the device disconnected")
            body = made_up_flash(boot=1 if self.outcome == "boots_app1" else 0)
            if self.outcome == "reads_differ" and self.reads == 2:
                body = body[:-1] + b"\x00"
            target.write_bytes(body)
            return RunResult(0, f"Read {FLASH_SIZE} bytes at 0x00000000")
        return RunResult(2, "not simulated")


@dataclass
class Job:
    id: str
    plan_id: str
    device_id: str
    outcome: str
    started_at: int
    state: str = "running"  # running, done, failed
    stages: dict[str, str] = field(default_factory=lambda: dict.fromkeys(STAGES, "waiting"))
    finished_at: int | None = None
    result: dict[str, Any] | None = None

    def to_json(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "plan_id": self.plan_id,
            "device_id": self.device_id,
            "outcome": self.outcome,
            "simulated": True,
            "state": self.state,
            "stages": [{"id": k, "state": v} for k, v in self.stages.items()],
            "started_at": self.started_at,
            "finished_at": self.finished_at,
            "result": self.result,
        }


class BackupFlow:
    """Backups taken from the page, one at a time, on simulated readers with a simulated esptool."""

    def __init__(
        self,
        source: SimulatedSource,
        data_dir: Path,
        journal: Journal,
        clock: Callable[[], float] = time.time,
        read_s: float = 1.2,
        free_bytes: Callable[[Path], int] | None = None,
    ) -> None:
        self.source = source
        self.folder = data_dir / "simulated" / "backups"
        self.clock = clock
        self.read_s = read_s
        self.free_bytes = free_bytes or (lambda p: shutil.disk_usage(p).free)
        self.ops = OperationsService(source=source, executor=self, clock=clock, journal=journal)
        self._outcomes: dict[str, str] = {}
        self._devices: dict[str, str] = {}
        self._jobs: dict[str, Job] = {}
        self._running: Job | None = None
        self._lock = threading.Lock()

    # --- prechecks and plan -------------------------------------------------------------------

    def _existing_parent(self) -> Path:
        path = self.folder
        while not path.exists() and path != path.parent:
            path = path.parent
        return path

    def prechecks(self, device: Device | None, outcome: str) -> list[dict[str, Any]]:
        checks: list[dict[str, Any]] = []

        def check(check_id: str, ok: bool, found: str) -> None:
            checks.append({"id": check_id, "ok": bool(ok), "found": found})

        check("reader_found", device is not None, device.label if device else "none")
        check("port_free", device is not None and device.mode != "busy", device.mode if device else "none")
        is_x4 = device is not None and (device.chip, device.flash_size) == ("ESP32-S3", "16MB")
        check("reader_is_x4pro", is_x4, f"{device.chip}, {device.flash_size}" if device else "none")
        version = SimulatedEsptool(outcome).run(["esptool", "version"], 60)
        check("esptool", version.code == 0, version.output if version.code == 0 else "not found")
        writable, why = self._folder_ready()
        check("folder_ready", writable, why)
        free = self.free_bytes(self._existing_parent())
        check(
            "free_space",
            free >= NEEDED_BYTES,
            f"{free // (1024 * 1024)} MB free, {NEEDED_BYTES // (1024 * 1024)} MB needed",
        )
        with self._lock:
            busy = self._running is not None
        check("no_job", not busy, "a backup is running" if busy else "none running")
        return checks

    def _folder_ready(self) -> tuple[bool, str]:
        try:
            self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            probe = self.folder / f".probe-{threading.get_ident()}"
            probe.write_bytes(b"")
            probe.unlink()
        except OSError as err:
            return False, f"not writable: {err.strerror or err}"
        return True, "simulated/backups, private"

    def prepare(self, device_id: str, outcome: str) -> dict[str, Any]:
        """The prechecks and, when all pass, a plan to confirm with its phrase."""
        if outcome not in OUTCOMES:
            raise Refused("bad_request", f"outcome must be one of {', '.join(OUTCOMES)}.")
        checks = self.prechecks(self.source.find(device_id), outcome)
        answer: dict[str, Any] = {"checks": checks, "ready": all(c["ok"] for c in checks), "simulated": True}
        if not answer["ready"]:
            failed = ",".join(c["id"] for c in checks if not c["ok"])
            self.ops.journal.append(self.clock(), "refused", "", "backup_prechecks", failed)
            return answer
        plan, expires_at = self.ops.plan(
            OperationRequest.from_json({"kind": "backup", "device_id": device_id})
        )
        with self._lock:
            self._outcomes[plan.id] = outcome
            self._devices[plan.id] = device_id
        answer["plan"] = plan.to_json()
        answer["expires_at"] = int(expires_at)
        return answer

    # --- the job ------------------------------------------------------------------------------

    def start(self, plan_id: str, phrase: str) -> Job:
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A backup is already running: wait for it to finish.")
        self.ops.confirm(plan_id, phrase)
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A backup is already running: wait for it to finish.")
            outcome = self._outcomes.get(plan_id, "works")
            now = int(self.clock())
            job = Job(
                id=hashlib.sha256(f"{plan_id}{now}".encode()).hexdigest()[:16],
                plan_id=plan_id,
                device_id=self._devices.get(plan_id, ""),
                outcome=outcome,
                started_at=now,
            )
            self._jobs[job.id] = job
            self._running = job
        threading.Thread(target=self._work, args=(job,), daemon=True, name=f"backup-{job.id}").start()
        return job

    def _work(self, job: Job) -> None:
        try:
            result = self.ops.execute(job.plan_id)
            payload: dict[str, Any] = result.to_json()
        except Refused as err:
            payload = {"executed": False, "code": err.code, "message": err.message, "would_run": []}
        except Exception as err:  # a job must always end, and say why
            # Its text may hold a path: the page is told the kind of error only.
            payload = {
                "executed": False,
                "code": "internal_error",
                "message": f"An unexpected error stopped the backup ({type(err).__name__}).",
                "would_run": [],
            }
        record = self._latest_record() if payload["code"] in KEPT else None
        with self._lock:
            if record is not None:
                payload["record"] = record
            job.result = payload
            job.state = "done" if payload["code"] == "backed_up" else "failed"
            job.finished_at = int(self.clock())
            self._running = None

    def run(self, plan: Plan) -> ExecutionResult:
        """Called by OperationsService.execute once the plan is confirmed and checked again."""
        with self._lock:
            job = self._running
            outcome = self._outcomes.pop(plan.id, "works")
        if job is None:
            return ExecutionResult(False, "no_job", "A backup runs only from the page's Start.", ())
        device = self.source.find(plan.request.device_id)
        executor = EsptoolExecutor(
            SimulatedEsptool(outcome, self.read_s),
            ("esptool",),
            device.port if device else "SIM?",
            self.folder.parent,
            lambda _sha: None,
            self.clock,
        )
        order: Iterator[str] = iter(("flash_id", "read_1", "read_2"))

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
        with self._lock:
            if result.code in KEPT:
                job.stages.update(flash_id="done", read_1="done", read_2="done")
                job.stages["checks"] = "done" if result.code == "backed_up" else "failed"
            else:
                for stage, value in job.stages.items():
                    if value == "running":
                        job.stages[stage] = "failed"
        return result

    def job(self, job_id: str) -> Job:
        with self._lock:
            job = self._jobs.get(job_id)
            if job is None:
                raise Refused("unknown_job", "No such backup job.")
            return job

    def job_json(self, job_id: str) -> dict[str, Any]:
        job = self.job(job_id)
        with self._lock:
            return job.to_json()

    # --- what is kept -------------------------------------------------------------------------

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
                    "read_only": kept.is_file() and not _writable(kept),
                    "simulated": True,
                }
            )
        return out

    def _latest_record(self) -> dict[str, Any] | None:
        records = self.records()
        return records[0] if records else None

    def listing(self) -> dict[str, Any]:
        return {"simulated": True, "folder": "simulated/backups", "records": self.records()}


def _writable(path: Path) -> bool:
    return bool(path.stat().st_mode & 0o222)
