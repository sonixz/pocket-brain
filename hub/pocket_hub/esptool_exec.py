"""The real executor: esptool, one phase per confirmed plan (D-063, D-065).

This is the only module of Pocket Hub allowed to start another program, and it starts only esptool
with argument lists built here from a confirmed plan. There is no shell, and nothing typed by a
person goes into an argument. The commands are the ones ``docs/flash-procedure.md`` established
with esptool 5.3.0:

=========  ===========================================================================================
identify   ``flash-id``, then the reader restarts into its firmware
backup     ``flash-id``, ``read-flash 0x0 16MB`` twice into two new files, then restart; the two
           SHA-256 must match and the backup must pass ``dump.check_backup``
flash_app  ``flash-id``, ``write-flash 0x10000 <verified image>``, ``verify-flash``, then restart; the
           image is recomputed just before, and the backup named by the plan is checked again
restore    ``flash-id``, ``write-flash 0x0 <kept backup>``, ``verify-flash``, then restart; only a backup
           this Hub kept read-only, that passes its checks, and that was read from this same reader
           (D-073: a keyed hash of its MAC, see reader_ref.py). Built in Loop 025 (D-072, proposed)
           for « My device »; the terminal command does not offer it
=========  ===========================================================================================

What esptool prints is read for the few values the checks need (flash size, manufacturer, device,
« Hash of data verified », « digest matched ») and then dropped: it carries the chip's MAC address,
which is never kept, shown or logged. When a ``reader_ref`` is given, the MAC is turned into its keyed
hash at once (reader_ref.py) and only that is kept.

Nothing here runs unless the owner started the Hub's ``hardware`` command with a port, made the
plan and typed its phrase (cli.py). Tests use a fake runner.
"""

from __future__ import annotations

import hashlib
import hmac
import json
import os
import re
import stat
import subprocess
import time
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Protocol

from .dump import check_backup
from .operations import APP_OFFSET, FLASH_SIZE, ExecutionResult, Plan

CHIP = "esp32s3"
FLASH_ID = {"size": "16MB", "manufacturer": "0b", "device": "4018"}  # docs/flash-procedure.md §4
TIMEOUT_S = {"flash-id": 60, "read-flash": 900, "write-flash": 600, "verify-flash": 600, "version": 60}
KEEP = ("--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep")


@dataclass(frozen=True)
class RunResult:
    code: int
    output: str


class Runner(Protocol):
    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult: ...


class SubprocessRunner:
    """Starts esptool: an argument list, never a shell; its output is returned, never printed."""

    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult:
        try:
            done = subprocess.run(  # noqa: S603 (fixed argument list, no shell)
                list(argv), capture_output=True, text=True, timeout=timeout_s, check=False, shell=False
            )
        except FileNotFoundError:
            return RunResult(127, "esptool not found")
        except subprocess.TimeoutExpired:
            return RunResult(124, "timed out")
        return RunResult(done.returncode, (done.stdout or "") + (done.stderr or ""))


def parse_flash_id(output: str) -> dict[str, str]:
    """The three values of ``flash-id`` the Hub checks. Everything else in the output is dropped."""
    found = {}
    for key, pattern in (
        ("size", r"Detected flash size:\s*(\S+)"),
        ("manufacturer", r"Manufacturer:\s*([0-9a-fA-F]+)"),
        ("device", r"Device:\s*([0-9a-fA-F]+)"),
    ):
        match = re.search(pattern, output)
        found[key] = match.group(1).lower() if match and key != "size" else (match.group(1) if match else "")
    return found


def protect(path: Path) -> None:
    """Read-only for everyone (on Windows: the read-only attribute). A kept backup is never rewritten."""
    os.chmod(path, stat.S_IREAD)


def file_sha256(path: Path) -> tuple[int, str]:
    digest, size = hashlib.sha256(), 0
    with path.open("rb") as handle:
        while block := handle.read(1 << 20):
            size += len(block)
            digest.update(block)
    return size, digest.hexdigest()


class EsptoolExecutor:
    """Runs one confirmed plan on the reader on `port`, step by step, stopping at the first doubt."""

    def __init__(
        self,
        runner: Runner,
        esptool: Sequence[str],
        port: str,
        data_dir: Path,
        image_for: Callable[[str], Path | None],
        clock: Callable[[], float] = time.time,
        reader_ref: Callable[[str], str] | None = None,
        allow_restore: bool = False,
    ) -> None:
        self.runner = runner
        self.esptool = tuple(esptool)
        self.port = port
        self.backups = data_dir / "backups"
        self.image_for = image_for
        self.clock = clock
        self.reader_ref = reader_ref
        self.allow_restore = allow_restore and reader_ref is not None  # « My device » only
        # The keyed hash of the MAC the last flash-id printed (never the MAC); "" when unknown.
        self.reader_seen = ""
        self.done: list[str] = []
        # Told the name of each esptool command just before it starts (the page shows progress).
        self.on_step: Callable[[str], None] | None = None

    # --- the commands, all of them ------------------------------------------------------------

    def _argv(self, before: str, after: str, *command: str) -> list[str]:
        return [
            *self.esptool,
            "--chip",
            CHIP,
            "--port",
            self.port,
            "--before",
            before,
            "--after",
            after,
            *command,
        ]

    def _step(self, name: str, argv: list[str]) -> RunResult:
        self.done.append(name)
        if self.on_step is not None:
            self.on_step(name)
        return self.runner.run(argv, TIMEOUT_S[argv[len(self.esptool) + 8]])

    def version(self) -> RunResult:
        """``esptool version``: opens no port. Used to say whether esptool is installed."""
        return self.runner.run([*self.esptool, "version"], TIMEOUT_S["version"])

    # --- the plan -----------------------------------------------------------------------------

    def run(self, plan: Plan) -> ExecutionResult:
        self.done = []
        kind = plan.request.kind
        try:
            if kind == "identify":
                return self._identify()
            if kind == "backup":
                return self._backup()
            if kind == "flash_app":
                return self._flash_app(plan)
            if kind == "restore" and self.allow_restore:
                return self._restore(plan)
            return self._stop(
                "restore_not_built",
                "Restore runs only from « My device », which checks that the backup is this reader's.",
            )
        except OSError as err:
            return self._stop(
                "file_error", f"A file could not be read or written ({err.strerror or type(err).__name__})."
            )

    def _result(self, code: str, message: str) -> ExecutionResult:
        return ExecutionResult(
            executed=bool(self.done), code=code, message=message, would_run=tuple(self.done)
        )

    def _stop(self, code: str, message: str) -> ExecutionResult:
        return self._result(code, message + " Stopped here; nothing after this step ran.")

    def _flash_id(self, after: str) -> ExecutionResult | None:
        res = self._step("flash-id", self._argv("default-reset", after, "flash-id"))
        if res.code != 0:
            return self._stop(
                "esptool_failed", f"flash-id failed (exit {res.code}): is the reader on {self.port}?"
            )
        found = parse_flash_id(res.output)
        self.reader_seen = self.reader_ref(res.output) if self.reader_ref is not None else ""
        if found != FLASH_ID:
            shown = ", ".join(f"{k} {v or '?'}" for k, v in found.items())
            return self._stop("wrong_flash", f"The flash id is not the X4 Pro's ({shown}).")
        return None

    def _identify(self) -> ExecutionResult:
        stop = self._flash_id("hard-reset")
        if stop:
            return stop
        return self._result(
            "identified", "flash-id: 16MB, manufacturer 0x0b, device 0x4018. The reader restarted."
        )

    def _backup(self) -> ExecutionResult:
        stop = self._flash_id("no-reset-stub")
        if stop:
            return stop
        self.backups.mkdir(mode=0o700, parents=True, exist_ok=True)
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime(self.clock()))
        first, second = self.backups / f"x4pro-{stamp}-a.bin", self.backups / f"x4pro-{stamp}-b.bin"
        size = f"{FLASH_SIZE:#x}"
        for path, after in ((first, "no-reset-stub"), (second, "hard-reset")):
            if path.exists():
                return self._stop("file_exists", f"{path.name} already exists: nothing overwritten.")
            res = self._step(
                "read-flash", self._argv("no-reset", after, "read-flash", "0x0", size, str(path))
            )
            if res.code != 0:
                # An unfinished pair is of no use, and a half-written file must not pass for a backup.
                for unfinished in (first, second):
                    unfinished.unlink(missing_ok=True)
                return self._stop(
                    "read_failed",
                    f"read-flash failed (exit {res.code}): was the reader unplugged? No file kept.",
                )
        size_a, sha_a = file_sha256(first)
        size_b, sha_b = file_sha256(second)
        if (size_a, sha_a) != (size_b, sha_b) or size_a != FLASH_SIZE:
            protect(first)
            protect(second)
            return self._stop(
                "reads_differ",
                "The two reads differ: both files are kept, read-only, in the backups folder for a look.",
            )
        second.unlink()
        checked = check_backup(first)
        record = {
            "file": first.name,
            "sha256": sha_a,
            "bytes": size_a,
            "taken_at": int(self.clock()),
            "checks": checked["checks"],
            "ok": checked["ok"],
        }
        if self.reader_seen:
            record["reader_ref"] = self.reader_seen
        record_path = self.backups / f"{first.stem}.json"
        record_path.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
        protect(first)
        protect(record_path)
        if not checked["ok"]:
            failed = ", ".join(c["id"] for c in checked["checks"] if not c["ok"])
            return self._stop(
                "backup_check_failed", f"The backup is kept but fails: {failed}. Nothing can be written."
            )
        return self._result(
            "backed_up", f"Backup {first.name}, read twice, SHA-256 {sha_a}. All checks passed."
        )

    def backup_record(self, sha256: str) -> dict[str, Any] | None:
        for path in sorted(self.backups.glob("x4pro-*.json")) if self.backups.is_dir() else []:
            record = json.loads(path.read_text(encoding="utf-8"))
            if record.get("sha256") == sha256:
                return dict(record)
        return None

    def _flash_app(self, plan: Plan) -> ExecutionResult:
        req = plan.request
        image = self.image_for(req.image_sha256)
        if image is None:
            return self._stop("image_not_verified", "The image is not a verified release on this computer.")
        record = self.backup_record(req.backup_sha256)
        if record is None:
            return self._stop("backup_unknown", "The plan names a backup this Hub did not take.")
        backup = self.backups / str(record["file"])
        checked = check_backup(backup, req.image_size)
        if not checked["ok"] or checked["sha256"] != req.backup_sha256:
            return self._stop(
                "backup_check_failed", "The backup file changed or no longer passes its checks."
            )
        if file_sha256(image) != (req.image_size, req.image_sha256):
            return self._stop("image_changed", "The image changed on disk since it was verified.")
        stop = self._flash_id("no-reset-stub")
        if stop:
            return stop
        offset = f"{APP_OFFSET:#x}"
        res = self._step(
            "write-flash", self._argv("no-reset", "no-reset-stub", "write-flash", *KEEP, offset, str(image))
        )
        if res.code != 0 or "Hash of data verified" not in res.output:
            return self._stop(
                "write_failed",
                f"write-flash did not confirm its hash (exit {res.code}). Do not unplug; see the rollback.",
            )
        res = self._step(
            "verify-flash", self._argv("no-reset", "hard-reset", "verify-flash", *KEEP, offset, str(image))
        )
        if res.code != 0 or "digest matched" not in res.output:
            return self._stop(
                "verify_failed", f"verify-flash did not match (exit {res.code}). See the rollback."
            )
        return self._result(
            "flashed",
            f"Image {req.image_sha256[:12]}… written at {offset} and verified. The reader restarted.",
        )

    def _restore(self, plan: Plan) -> ExecutionResult:
        """Writes a kept backup back over the whole flash, then verifies it (D-072, D-073)."""
        req = plan.request
        record = self.backup_record(req.image_sha256)
        if record is None or req.backup_sha256 != req.image_sha256:
            return self._stop("backup_unknown", "The plan names a backup this Hub did not take.")
        expected = str(record.get("reader_ref", ""))
        if not expected:
            return self._stop(
                "no_reader_ref", "This backup does not say which reader it came from: it cannot be restored."
            )
        backup = self.backups / str(record["file"])
        if os.access(backup, os.W_OK):
            return self._stop("backup_not_protected", "The backup is no longer read-only: it is not trusted.")
        checked = check_backup(backup)
        if not checked["ok"] or checked["sha256"] != req.image_sha256:
            return self._stop(
                "backup_check_failed", "The backup file changed or no longer passes its checks."
            )
        if file_sha256(backup) != (FLASH_SIZE, req.image_sha256):
            return self._stop("backup_check_failed", "The backup is not a whole 16 MB copy.")
        stop = self._flash_id("no-reset-stub")
        if stop:
            return stop
        if not self.reader_seen or not hmac_equal(self.reader_seen, expected):
            return self._stop(
                "other_reader", "This backup was read from another reader. Nothing was written."
            )
        res = self._step(
            "write-flash", self._argv("no-reset", "no-reset-stub", "write-flash", *KEEP, "0x0", str(backup))
        )
        if res.code != 0 or "Hash of data verified" not in res.output:
            return self._stop(
                "write_failed",
                f"write-flash did not confirm its hash (exit {res.code}). Do not unplug; restore again.",
            )
        res = self._step(
            "verify-flash", self._argv("no-reset", "hard-reset", "verify-flash", *KEEP, "0x0", str(backup))
        )
        if res.code != 0 or "digest matched" not in res.output:
            return self._stop(
                "verify_failed", f"verify-flash did not match (exit {res.code}). Restore again."
            )
        return self._result(
            "restored",
            f"Backup {record['file']} written at 0x0 and verified. The reader restarted.",
        )


def hmac_equal(a: str, b: str) -> bool:
    return hmac.compare_digest(a.encode("ascii"), b.encode("ascii"))
