"""The page's jobs: a backup (Loop 020), an install (Loop 021) and a rollback rehearsal (Loop 023),
each with prechecks, a plan, its phrase, a job with progress, and protected files.

An install is planned only with a backup this Hub kept and checked (it must pass ``check_backup``
with the new image's size: partition table, app0 at 0x10000 and booted, room for the image), so the
backup is part of every install plan, never an option.

The workflow is the real one: the same plan and phrase rules (operations.py), the same executor and
the same backup checks (esptool_exec.py, dump.py) the terminal command uses. Only two parts are
simulated, and in this version they cannot be swapped from the page:

- the reader comes from the simulated bench (devices.py);
- esptool is ``SimulatedEsptool``: it starts no program and opens no port. It answers like
  esptool 5.3.0 from a made-up 16 MB flash, and can be told to fail in the ways listed in
  ``OUTCOMES`` and ``UPDATE_OUTCOMES`` so that every error the page must handle can be seen. Its
  ``write-flash`` writes nothing anywhere: the image is only read to check that it exists.

A rollback writes a kept backup back over the whole flash (the ``restore`` plan, docs/flash-procedure.md
§4b). The Hub's real executor does not build it and still refuses it (``restore_not_built``): the
rehearsal here runs the §4b commands against ``SimulatedEsptool`` only, so the page can show what a
rollback asks for and how it can fail, without adding a real way to write 16 MB.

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
from .dump import check_backup
from .esptool_exec import EsptoolExecutor, RunResult
from .firmware import APP_DESC_MAGIC, IMAGE_NAME
from .operations import (
    BACKUP_MAX_AGE_S,
    FLASH_SIZE,
    ExecutionResult,
    Journal,
    OperationRequest,
    OperationsService,
    Plan,
    Refused,
)
from .releases import Catalogue
from .update import prechecks as release_prechecks

OUTCOMES = ("works", "unplugged", "reads_differ", "wrong_flash", "boots_app1")
STAGES = ("flash_id", "read_1", "read_2", "checks")
UPDATE_OUTCOMES = ("works", "unplugged", "verify_fails", "wrong_flash")
UPDATE_STAGES = ("recheck", "flash_id", "write", "verify")
ROLLBACK_OUTCOMES = UPDATE_OUTCOMES
ROLLBACK_STAGES = UPDATE_STAGES
STAGES_OF = {"backup": STAGES, "flash_app": UPDATE_STAGES, "restore": ROLLBACK_STAGES}
OUTCOMES_OF = {"backup": OUTCOMES, "flash_app": UPDATE_OUTCOMES, "restore": ROLLBACK_OUTCOMES}
DONE = frozenset({"backed_up", "flashed", "restored"})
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
UPDATE_CHECK_IDS = (
    "device",
    "running",
    "hardware",
    "release_verified",
    "release_compatible",
    "upgrade_path",
    "not_same",
    "backup_kept",
    "backup",
    "backup_passes",
    "esptool",
    "no_job",
)
ROLLBACK_CHECK_IDS = (
    "device",
    "hardware",
    "backup_kept",
    "backup_passes",
    "backup_fresh",
    "esptool",
    "no_job",
)
SIM_VERSION = "simulated esptool 5.3.0 (no program, no port)"
_FLASH_ID = "Manufacturer: 0b\nDevice: 4018\nDetected flash size: {size}\n"


def made_up_mac(reader: int) -> str:
    """A made-up, locally administered MAC (02:…), different for each simulated reader."""
    return ":".join(["02", "00", "00", "00", "00", f"{reader % 256:02x}"])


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
        if outcome not in OUTCOMES and outcome not in UPDATE_OUTCOMES:
            raise ValueError(outcome)
        self.outcome = outcome
        self.read_s = read_s
        self.reads = 0
        self.reader = 1  # which made-up reader is plugged in: tests change it to plug « another » one

    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult:
        if argv[-1] == "version":
            return RunResult(0, SIM_VERSION)
        command = next(
            (a for a in argv if a in {"flash-id", "read-flash", "write-flash", "verify-flash"}), ""
        )
        if command == "flash-id":
            size = "4MB" if self.outcome == "wrong_flash" else "16MB"
            return RunResult(0, _FLASH_ID.format(size=size) + f"MAC: {made_up_mac(self.reader)}\n")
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
        if command in {"write-flash", "verify-flash"}:
            # The image is opened to prove it is there; nothing is written anywhere.
            image = Path(argv[-1])
            image_bytes = image.stat().st_size
            at = int(argv[-2], 16)
            time.sleep(self.read_s)
            if command == "write-flash":
                if self.outcome == "unplugged":
                    return RunResult(2, "A serial exception error occurred: the device disconnected")
                return RunResult(0, f"Wrote {image_bytes} bytes at {at:#010x}.\nHash of data verified.")
            if self.outcome == "verify_fails":
                return RunResult(2, "Verification failed: the flash content differs from the image")
            return RunResult(
                0, f"Verifying {image_bytes} bytes at {at:#010x}...\n-- verify OK (digest matched)"
            )
        return RunResult(2, "not simulated")


@dataclass
class Job:
    id: str
    plan_id: str
    device_id: str
    outcome: str
    started_at: int
    kind: str = "backup"  # backup, flash_app or restore (the rollback rehearsal)
    state: str = "running"  # running, done, failed
    stages: dict[str, str] = field(default_factory=dict)
    finished_at: int | None = None
    result: dict[str, Any] | None = None

    def __post_init__(self) -> None:
        if not self.stages:
            self.stages = dict.fromkeys(STAGES_OF[self.kind], "waiting")

    def to_json(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "kind": self.kind,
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
    """Backups and installs from the page, one job at a time, on simulated readers with a simulated
    esptool. Installs need the catalogue of verified releases on this computer."""

    def __init__(
        self,
        source: SimulatedSource,
        data_dir: Path,
        journal: Journal,
        clock: Callable[[], float] = time.time,
        read_s: float = 1.2,
        free_bytes: Callable[[Path], int] | None = None,
        catalogue: Catalogue | None = None,
    ) -> None:
        self.source = source
        self.catalogue = catalogue
        self.folder = data_dir / "simulated" / "backups"
        self.clock = clock
        self.read_s = read_s
        self.free_bytes = free_bytes or (lambda p: shutil.disk_usage(p).free)
        self.ops = OperationsService(source=source, executor=self, clock=clock, journal=journal)
        self._outcomes: dict[str, str] = {}
        self._devices: dict[str, str] = {}
        self._kinds: dict[str, str] = {}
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
        check("no_job", not busy, "a job is running" if busy else "none running")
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
        return self._planned(answer, plan, expires_at, device_id, outcome)

    def _planned(
        self, answer: dict[str, Any], plan: Plan, expires_at: float, device_id: str, outcome: str
    ) -> dict[str, Any]:
        with self._lock:
            self._outcomes[plan.id] = outcome
            self._devices[plan.id] = device_id
            self._kinds[plan.id] = plan.request.kind
        answer["plan"] = plan.to_json()
        answer["expires_at"] = int(expires_at)
        return answer

    # --- an install: a verified release, a kept backup, every check -----------------------------

    def _image_for(self, sha256: str) -> Path | None:
        found = self.catalogue.find_image(sha256) if self.catalogue else None
        return self.catalogue.folder / str(found["tag"]) / IMAGE_NAME if found and self.catalogue else None

    def update_prechecks(
        self, device: Device | None, release: dict[str, Any] | None, backup_file: str, outcome: str
    ) -> dict[str, Any]:
        """Every check of an install, passed or not, in the order of ``UPDATE_CHECK_IDS``."""
        record = next((r for r in self.records() if r["file"] == backup_file), None)
        sha = str(record["sha256"]) if record else ""
        taken_at = int(record["taken_at"] or 0) if record else 0
        base = release_prechecks(device, release, sha, taken_at, self.clock())
        by_id = {c["id"]: c for c in base["checks"]}
        kept = record is not None and bool(record["present"]) and bool(record["read_only"])
        if record is None:
            kept_found = "choose a backup this Hub took"
        else:
            kept_found = "kept, read-only" if kept else "missing or writable"
        image_bytes = int(release.get("image_bytes", 0)) if release and "problem" not in release else 0
        if kept and record is not None:
            checked = check_backup(self.folder / str(record["file"]), image_bytes)
            failed = [c["id"] for c in checked["checks"] if not c["ok"]]
            passes = not failed and checked["sha256"] == sha
            passes_found = (
                f"all {len(checked['checks'])} pass"
                if passes
                else "fails: " + (", ".join(failed) or "digest")
            )
        else:
            passes, passes_found = False, "no backup to read"
        version = SimulatedEsptool(outcome).run(["esptool", "version"], 60)
        with self._lock:
            busy = self._running is not None
        extra = {
            "backup_kept": {"id": "backup_kept", "ok": kept, "found": kept_found},
            "backup_passes": {"id": "backup_passes", "ok": passes, "found": passes_found},
            "esptool": {
                "id": "esptool",
                "ok": version.code == 0,
                "found": version.output if version.code == 0 else "not found",
            },
            "no_job": {
                "id": "no_job",
                "ok": not busy,
                "found": "a job is running" if busy else "none running",
            },
        }
        checks = [by_id.get(i) or extra[i] for i in UPDATE_CHECK_IDS]
        ready = all(c["ok"] for c in checks) and "request" in base
        out: dict[str, Any] = {
            "checks": checks,
            "ready": ready,
            "from": base["from"],
            "to": base["to"],
            "simulated": True,
        }
        if ready:
            out["request"] = base["request"]
        return out

    def prepare_update(self, device_id: str, tag: str, backup_file: str, outcome: str) -> dict[str, Any]:
        """The install's prechecks and, when all pass, a ``flash_app`` plan naming the backup."""
        if outcome not in UPDATE_OUTCOMES:
            raise Refused("bad_request", f"outcome must be one of {', '.join(UPDATE_OUTCOMES)}.")
        if self.catalogue is None:
            raise Refused("releases_off", "Firmware releases are off in this Hub.")
        release = next((r for r in self.catalogue.local() if r.get("tag") == tag), None)
        answer = self.update_prechecks(self.source.find(device_id), release, backup_file, outcome)
        if not answer["ready"]:
            failed = ",".join(c["id"] for c in answer["checks"] if not c["ok"])
            self.ops.journal.append(self.clock(), "refused", "", "update_prechecks", failed)
            return answer
        request = answer.pop("request")
        plan, expires_at = self.ops.plan(OperationRequest.from_json(request))
        return self._planned(answer, plan, expires_at, device_id, outcome)

    # --- a rollback: a kept backup written back over the whole flash, rehearsed -----------------

    def rollback_prechecks(self, device: Device | None, backup_file: str, outcome: str) -> dict[str, Any]:
        """Every check of a rollback, in the order of ``ROLLBACK_CHECK_IDS``."""
        checks: list[dict[str, Any]] = []

        def check(check_id: str, ok: bool, found: str) -> None:
            checks.append({"id": check_id, "ok": bool(ok), "found": found})

        check("device", device is not None, device.label if device else "none")
        is_x4 = device is not None and (device.chip, device.flash_size) == ("ESP32-S3", "16MB")
        check("hardware", is_x4, f"{device.chip}, {device.flash_size}" if device else "none")
        record = next((r for r in self.records() if r["file"] == backup_file), None)
        kept = record is not None and bool(record["present"]) and bool(record["read_only"])
        if record is None:
            check("backup_kept", False, "choose a backup this Hub took")
        else:
            check("backup_kept", kept, "kept, read-only" if kept else "missing or writable")
        sha = str(record["sha256"]) if record else ""
        if kept and record is not None:
            checked = check_backup(self.folder / str(record["file"]))
            failed = [c["id"] for c in checked["checks"] if not c["ok"]]
            passes = not failed and checked["sha256"] == sha
            check(
                "backup_passes",
                passes,
                f"all {len(checked['checks'])} pass"
                if passes
                else "fails: " + (", ".join(failed) or "digest"),
            )
        else:
            check("backup_passes", False, "no backup to read")
        taken_at = int(record["taken_at"] or 0) if record else 0
        age = self.clock() - taken_at
        fresh = record is not None and 0 <= age <= BACKUP_MAX_AGE_S
        check(
            "backup_fresh",
            fresh,
            f"taken {int(age // 60)} min ago, limit {BACKUP_MAX_AGE_S // 3600} h" if record else "none",
        )
        version = SimulatedEsptool(outcome).run(["esptool", "version"], 60)
        check("esptool", version.code == 0, version.output if version.code == 0 else "not found")
        with self._lock:
            busy = self._running is not None
        check("no_job", not busy, "a job is running" if busy else "none running")
        out: dict[str, Any] = {"checks": checks, "ready": all(c["ok"] for c in checks), "simulated": True}
        if out["ready"]:
            out["request"] = {
                "kind": "restore",
                "device_id": device.id if device else "",
                "image_sha256": sha,
                "image_size": FLASH_SIZE,
                "backup_sha256": sha,
                "backup_taken_at": taken_at,
            }
        return out

    def prepare_rollback(self, device_id: str, backup_file: str, outcome: str) -> dict[str, Any]:
        """The rollback's prechecks and, when all pass, a ``restore`` plan naming the backup."""
        if outcome not in ROLLBACK_OUTCOMES:
            raise Refused("bad_request", f"outcome must be one of {', '.join(ROLLBACK_OUTCOMES)}.")
        answer = self.rollback_prechecks(self.source.find(device_id), backup_file, outcome)
        if not answer["ready"]:
            failed = ",".join(c["id"] for c in answer["checks"] if not c["ok"])
            self.ops.journal.append(self.clock(), "refused", "", "rollback_prechecks", failed)
            return answer
        request = answer.pop("request")
        plan, expires_at = self.ops.plan(OperationRequest.from_json(request))
        return self._planned(answer, plan, expires_at, device_id, outcome)

    # --- the job ------------------------------------------------------------------------------

    def start(self, plan_id: str, phrase: str) -> Job:
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A job is already running: wait for it to finish.")
        self.ops.confirm(plan_id, phrase)
        with self._lock:
            if self._running is not None:
                raise Refused("job_running", "A job is already running: wait for it to finish.")
            outcome = self._outcomes.get(plan_id, "works")
            kind = self._kinds.get(plan_id, "backup")
            now = int(self.clock())
            job = Job(
                id=hashlib.sha256(f"{plan_id}{now}".encode()).hexdigest()[:16],
                plan_id=plan_id,
                device_id=self._devices.get(plan_id, ""),
                outcome=outcome,
                started_at=now,
                kind=kind,
            )
            self._jobs[job.id] = job
            self._running = job
        threading.Thread(target=self._work, args=(job,), daemon=True, name=f"{kind}-{job.id}").start()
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
                "message": f"An unexpected error stopped the job ({type(err).__name__}).",
                "would_run": [],
            }
        record = self._latest_record() if job.kind == "backup" and payload["code"] in KEPT else None
        with self._lock:
            if record is not None:
                payload["record"] = record
            job.result = payload
            job.state = "done" if payload["code"] in DONE else "failed"
            job.finished_at = int(self.clock())
            self._running = None

    def run(self, plan: Plan) -> ExecutionResult:
        """Called by OperationsService.execute once the plan is confirmed and checked again."""
        with self._lock:
            job = self._running
            outcome = self._outcomes.pop(plan.id, "works")
        if job is None:
            return ExecutionResult(False, "no_job", "A job runs only from the page's Start.", ())
        device = self.source.find(plan.request.device_id)
        if plan.request.kind == "restore":
            return self._run_rollback(SimulatedEsptool(outcome, self.read_s), plan, job)
        executor = EsptoolExecutor(
            SimulatedEsptool(outcome, self.read_s),
            ("esptool",),
            device.port if device else "SIM?",
            self.folder.parent,
            self._image_for,
            self.clock,
        )
        if plan.request.kind == "flash_app":
            return self._run_install(executor, plan, job)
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

    def _run_install(self, executor: EsptoolExecutor, plan: Plan, job: Job) -> ExecutionResult:
        with self._lock:
            job.stages["recheck"] = "running"
        order: Iterator[str] = iter(("flash_id", "write", "verify"))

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
            for stage, value in job.stages.items():
                if value == "running":
                    job.stages[stage] = "done" if result.code == "flashed" else "failed"
        if result.code == "flashed":
            result = ExecutionResult(
                result.executed,
                result.code,
                result.message.replace("The reader restarted.", "")
                + "Simulated: nothing was written to any reader.",
                result.would_run,
            )
        return result

    def _run_rollback(self, esptool: SimulatedEsptool, plan: Plan, job: Job) -> ExecutionResult:
        """The §4b commands against the simulated esptool only. Never given a real runner."""
        done: list[str] = []

        def stage(name: str, state: str) -> None:
            with self._lock:
                job.stages[name] = state

        def stop(at: str, code: str, message: str) -> ExecutionResult:
            stage(at, "failed")
            return ExecutionResult(
                bool(done), code, message + " Stopped here; nothing after this step ran.", tuple(done)
            )

        req = plan.request
        stage("recheck", "running")
        record = next((r for r in self.records() if r["sha256"] == req.backup_sha256), None)
        path = self.folder / str(record["file"]) if record else None
        if path is None or not path.is_file():
            return stop("recheck", "backup_unknown", "The plan names a backup this Hub does not keep.")
        checked = check_backup(path)
        if not checked["ok"] or checked["sha256"] != req.backup_sha256:
            return stop(
                "recheck", "backup_check_failed", "The backup changed or no longer passes its checks."
            )
        stage("recheck", "done")
        base = ["esptool", "--chip", "esp32s3", "--port", "SIM", "--baud", "460800"]
        keep = ["--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep"]
        stage("flash_id", "running")
        done.append("flash-id")
        res = esptool.run([*base, "--before", "default-reset", "--after", "no-reset-stub", "flash-id"], 60)
        if res.code != 0 or "16MB" not in res.output:
            return stop("flash_id", "wrong_flash", "The flash id is not the X4 Pro's 16 MB.")
        stage("flash_id", "done")
        stage("write", "running")
        done.append("write-flash 0x0")
        res = esptool.run(
            [
                *base,
                "--before",
                "no-reset",
                "--after",
                "no-reset-stub",
                "write-flash",
                *keep,
                "0x0",
                str(path),
            ],
            600,
        )
        if res.code != 0 or "Hash of data verified" not in res.output:
            return stop(
                "write",
                "write_failed",
                f"write-flash did not confirm its hash (exit {res.code}). With a real reader: do not "
                "unplug it, run the same three commands again.",
            )
        stage("write", "done")
        stage("verify", "running")
        done.append("verify-flash 0x0")
        res = esptool.run(
            [*base, "--before", "no-reset", "--after", "hard-reset", "verify-flash", *keep, "0x0", str(path)],
            600,
        )
        if res.code != 0 or "digest matched" not in res.output:
            return stop("verify", "verify_failed", f"verify-flash did not match (exit {res.code}).")
        stage("verify", "done")
        return ExecutionResult(
            True,
            "restored",
            f"Backup {path.name} written back from 0x0 and verified. "
            "Simulated: nothing was written to any reader. The Hub does not do a real rollback: it "
            "stays the manual procedure of docs/flash-procedure.md §4b.",
            tuple(done),
        )

    def job(self, job_id: str) -> Job:
        with self._lock:
            job = self._jobs.get(job_id)
            if job is None:
                raise Refused("unknown_job", "No such job.")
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
