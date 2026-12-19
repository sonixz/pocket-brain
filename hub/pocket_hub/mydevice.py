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

Since Loop 025 (D-072, proposed), the two writes, built and tested with a simulated esptool only:

- **install a firmware** (``flash_app``): a release verified on this computer, written at 0x10000 and
  verified, with a real backup of this same reader less than 24 hours old;
- **restore a backup** (``restore``): a backup this Hub kept read-only, that passes its checks and was
  read from this same reader (D-073, reader_ref.py), written at 0x0 and verified.

Both stay behind a lock: closed at every launch, opened only by the owner typing a sentence in the
page, closed again with one click. With it closed, no write is planned, and a plan made while it was
open stops before esptool if it was closed since. Erase and eFuse operations do not exist anywhere in
the Hub.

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
    BACKUP_MAX_AGE_S,
    FLASH_SIZE,
    ExecutionResult,
    Journal,
    OperationRequest,
    OperationsService,
    Plan,
    Refused,
)
from .reader_ref import ReaderRef

READS = ("identify", "backup")
WRITES = ("flash_app", "restore")  # Loop 025 (D-072): behind the lock, never run by this project
BUILT = READS + WRITES
LATER: tuple[str, ...] = ()
STAGES = {
    "identify": ("flash_id",),
    "backup": ("flash_id", "read_1", "read_2", "checks"),
    "flash_app": ("flash_id", "write", "verify"),
    "restore": ("flash_id", "write", "verify"),
}
# The sentence the owner types to open the lock, in either language of the page.
WRITE_SENTENCES = ("write to my reader", "écrire sur ma liseuse")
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
    "flash_app": (
        "writes_open",
        "port_chosen",
        "port_listed",
        "identified",
        "release",
        "backup",
        "same_reader",
        "esptool",
        "no_job",
    ),
    "restore": (
        "writes_open",
        "port_chosen",
        "port_listed",
        "identified",
        "backup",
        "same_reader",
        "esptool",
        "no_job",
    ),
}
DONE = frozenset({"identified", "backed_up", "flashed", "restored"})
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
        catalogue: Any = None,
    ) -> None:
        self.usb = usb
        self.data_dir = data_dir
        self.folder = data_dir / "backups"
        self.runner_factory = runner_factory
        self.esptool = tuple(esptool)
        self.clock = clock
        self.free_bytes = free_bytes or (lambda p: shutil.disk_usage(p).free)
        self.catalogue = catalogue  # releases.Catalogue: verified releases on this computer
        self.reader_ref = ReaderRef(data_dir)
        self.writes_open = False  # closed at every launch (D-072)
        self._refs: dict[str, str] = {}  # port -> keyed hash of the MAC its last identify printed
        self.journal = Journal()
        self.chosen = ChosenPort(usb)
        self.ops = OperationsService(source=self.chosen, executor=self, clock=clock, journal=self.journal)
        self._identified: dict[str, int] = {}
        self._kinds: dict[str, str] = {}
        self._targets: dict[str, dict[str, Any]] = {}  # plan id -> what the plan writes, for the page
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

    def prechecks(self, kind: str, tag: str = "", backup: str = "") -> list[dict[str, Any]]:
        checks: list[dict[str, Any]] = []

        def check(check_id: str, ok: bool, found: str) -> None:
            checks.append({"id": check_id, "ok": bool(ok), "found": found})

        if kind in WRITES:
            check("writes_open", self.writes_open, "open" if self.writes_open else "locked")
        port = self.chosen.port
        check("port_chosen", port is not None, port or "none chosen")
        device = self.chosen.current()
        check(
            "port_listed",
            device is not None,
            "possibly your X4 Pro (303A:1001)" if device else "not listed as possibly an X4 Pro",
        )
        if kind != "identify":
            at = self._identified.get(port or "", 0)
            age = self.clock() - at
            fresh = at > 0 and 0 <= age <= IDENTIFY_FRESH_S
            check(
                "identified",
                fresh,
                f"{int(age // 60)} min ago, limit {IDENTIFY_FRESH_S // 60} min" if at else "not yet",
            )
        if kind == "flash_app":
            release = self._release(tag)
            check(
                "release",
                release is not None,
                f"{tag} verified on this computer" if release else f"no verified release {tag or '?'} here",
            )
        if kind in WRITES:
            record = self._backup_for(kind, backup)
            check("backup", record is not None and record["usable"], self._backup_words(kind, record))
            ref = self._refs.get(port or "", "")
            same = bool(record and ref and record.get("reader_ref") and record["reader_ref"] == ref)
            check(
                "same_reader",
                same,
                "read from this reader"
                if same
                else "the backup does not say which reader it came from"
                if record and not record.get("reader_ref")
                else "not shown: identify this reader, then use one of its backups",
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

    def prepare(self, kind: str, tag: str = "", backup: str = "") -> dict[str, Any]:
        """The checks and, when all pass, a plan to confirm with its phrase."""
        self._need_on()
        if kind not in BUILT:
            raise Refused("unknown_operation", "Only identify, backup, install and restore are offered here.")
        checks = self.prechecks(kind, tag, backup)
        answer: dict[str, Any] = {
            "kind": kind,
            "checks": checks,
            "ready": all(c["ok"] for c in checks),
            "real": True,
            "write": kind in WRITES,
            "port": self.chosen.port,
        }
        if not answer["ready"]:
            failed = ",".join(c["id"] for c in checks if not c["ok"])
            self._note("refused", "", f"{kind}_prechecks", failed)
            return answer
        device = self.chosen.current()
        if device is None:  # unplugged between the check and now
            raise Refused("no_device", "The reader is no longer listed on this port. Nothing was planned.")
        request: dict[str, Any] = {"kind": kind, "device_id": device.id}
        target: dict[str, Any] = {}
        if kind in WRITES:
            record = assert_usable(self._backup_for(kind, backup))
            request.update(backup_sha256=record["sha256"], backup_taken_at=int(record["taken_at"]))
            target["backup"] = record["file"]
            if kind == "flash_app":
                release = self._release(tag)
                if release is None:
                    raise Refused("image_not_verified", "The release is no longer verified here.")
                request.update(image_sha256=release["image_sha256"], image_size=int(release["image_bytes"]))
                target["tag"] = tag
            else:
                request.update(image_sha256=record["sha256"], image_size=FLASH_SIZE)
        plan, expires_at = self.ops.plan(OperationRequest.from_json(request))
        self._persist()
        with self._lock:
            self._kinds[plan.id] = kind
            self._targets[plan.id] = target
        answer["plan"] = plan.to_json()
        answer["expires_at"] = int(expires_at)
        answer["target"] = target
        return answer

    # --- the lock on writes (D-072) -------------------------------------------------------------

    def open_writes(self, sentence: str) -> dict[str, Any]:
        self._need_on()
        typed = " ".join(str(sentence).split()).lower()
        if typed not in WRITE_SENTENCES:
            self._note("refused", "", "writes_lock", "sentence not typed")
            raise Refused(
                "wrong_sentence", "Type the sentence exactly to allow writes. The lock stays closed."
            )
        self.writes_open = True
        self._note("writes_opened", "", "ok", "until closed or the Hub stops")
        return self.view()

    def close_writes(self) -> dict[str, Any]:
        was, self.writes_open = self.writes_open, False
        if was:
            self._note("writes_closed", "", "ok", "")
        return self.view()

    def _release(self, tag: str) -> dict[str, Any] | None:
        if self.catalogue is None or not tag:
            return None
        found = next((r for r in self.catalogue.local() if r.get("tag") == tag and r.get("compatible")), None)
        return dict(found) if found else None

    def _backup_for(self, kind: str, file: str) -> dict[str, Any] | None:
        """The real backup a write would rely on: the one named (restore) or the newest (install)."""
        port = self.chosen.port or ""
        ref = self._refs.get(port, "")
        records = self._raw_records()
        if kind == "restore":
            found = next((r for r in records if r.get("file") == file), None)
        else:
            mine = [r for r in records if ref and r.get("reader_ref") == ref]
            found = mine[0] if mine else None
        if found is None:
            return None
        age = self.clock() - float(found.get("taken_at") or 0)
        path = self.folder / str(found.get("file", ""))
        found["fresh"] = 0 <= age <= BACKUP_MAX_AGE_S
        found["protected"] = path.is_file() and not bool(path.stat().st_mode & 0o222)
        found["usable"] = bool(found.get("ok")) and found["fresh"] and found["protected"]
        return found

    @staticmethod
    def _backup_words(kind: str, record: dict[str, Any] | None) -> str:
        if record is None:
            return "none chosen" if kind == "restore" else "no backup of this reader yet"
        if not record.get("ok"):
            return f"{record['file']} fails its checks"
        if not record["protected"]:
            return f"{record['file']} is no longer read-only"
        if not record["fresh"]:
            return f"{record['file']} is older than {BACKUP_MAX_AGE_S // 3600} hours"
        return f"{record['file']}, passes its checks, read-only"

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
        # The journal file is whole before anyone can see the job as finished.
        self._persist()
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
            return ExecutionResult(False, "unknown_operation", "No such real action.", ())
        if kind in WRITES and not self.writes_open:
            # The lock was closed after the plan was made: nothing is sent to the reader.
            return ExecutionResult(
                False, "writes_locked", "Writes were locked again before the start. Nothing ran.", ()
            )
        executor = EsptoolExecutor(
            self._runner(),
            self.esptool,
            job.port,
            self.data_dir,
            self._image_path,
            self.clock,
            reader_ref=self.reader_ref.of,
            allow_restore=kind == "restore",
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
        if kind == "identify" and result.code == "identified":
            with self._lock:
                self._refs[job.port] = executor.reader_seen
        if kind == "backup" and result.code in KEPT:
            with self._lock:
                job.stages.update(flash_id="done", read_1="done", read_2="done")
                job.stages["checks"] = "done" if result.code == "backed_up" else "failed"
        return result

    def _image_path(self, sha256: str) -> Path | None:
        if self.catalogue is None:
            return None
        found = self.catalogue.find_image(sha256)
        return Path(self.catalogue.folder) / str(found["tag"]) / "firmware.bin" if found else None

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

    def _raw_records(self) -> list[dict[str, Any]]:
        """The records on disk, newest first, with their reader reference (never sent to the page)."""
        out = []
        for path in sorted(self.folder.glob("x4pro-*.json"), reverse=True) if self.folder.is_dir() else []:
            try:
                record = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if isinstance(record, dict):
                out.append(record)
        return out

    def records(self) -> list[dict[str, Any]]:
        out = []
        ref = self._refs.get(self.chosen.port or "", "")
        for record in self._raw_records():
            kept = self.folder / str(record.get("file", ""))
            mine = record.get("reader_ref")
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
                    # Whether it says which reader it came from, and if that is the one identified now.
                    "reader_known": bool(mine),
                    "this_reader": bool(mine and ref and mine == ref),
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
            "writes": list(WRITES),
            "writes_open": self.writes_open,
            "identified_reader": bool(self._refs.get(port or "")),
            "releases": self._releases(),
            "journal": entries[-20:],
            "chain_ok": self.journal.verify(entries),
        }

    def _releases(self) -> list[dict[str, Any]]:
        if self.catalogue is None or self.state != "on":
            return []
        return [
            {"tag": r.get("tag"), "version": r.get("version"), "image_sha256": r.get("image_sha256")}
            for r in self.catalogue.local()
            if r.get("compatible")
        ]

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


def assert_usable(record: dict[str, Any] | None) -> dict[str, Any]:
    if record is None or not record.get("usable"):
        raise Refused("backup_required", "No usable backup of this reader: take one first.")
    return record
