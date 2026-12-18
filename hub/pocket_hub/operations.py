"""Deterministic device operations: plan, confirm, then hand to an executor.

The rules, in order:

1. Only four operations exist: ``identify`` (ask the chip for its flash id),
   ``backup`` (read the whole flash), ``restore`` (write a whole-flash image
   back) and ``flash_app`` (write an app image at 0x10000). Erase and eFuse
   operations cannot be expressed.
2. A plan is built from a request and the device it names. Same inputs, same
   plan: its id is the SHA-256 of its canonical JSON and the confirmation
   phrase is derived from that id. The clock never enters the id.
3. A write needs the digest of a backup of that device taken less than
   ``BACKUP_MAX_AGE_S`` ago, and the image's digest and size.
4. A plan expires ``PLAN_TTL_S`` after it is made. It must be confirmed with
   its exact phrase, then it can be handed to the executor once.
5. Every event, accepted or refused, goes to a hash-chained journal.

In this version the only executor is ``DryRunExecutor``: it refuses every
hardware action and returns the steps that would have run.
"""

from __future__ import annotations

import hashlib
import json
import re
import threading
import time
from collections.abc import Callable, Mapping
from dataclasses import dataclass, field
from typing import Any, Protocol

from .devices import Device

PLAN_FORMAT = "pocket-hub.plan/1"
KINDS = ("identify", "backup", "restore", "flash_app")
READ_KINDS = frozenset({"identify", "backup"})
WRITE_KINDS = frozenset({"restore", "flash_app"})
VERBS = {"identify": "identify", "backup": "backup", "restore": "restore", "flash_app": "flash"}

FLASH_SIZE = 16 * 1024 * 1024  # X4 Pro: 16 MB (docs/hardware-audit.md)
APP_OFFSET = 0x10000  # app0 (partitions/x4pro-16MB.csv)
APP_SLOT_SIZE = 0x640000  # 6 553 600 bytes, the firmware size gate
PLAN_TTL_S = 300
BACKUP_MAX_AGE_S = 24 * 3600

_HEX64 = re.compile(r"[0-9a-f]{64}")
_GENESIS = "0" * 64

Clock = Callable[[], float]


class DeviceSource(Protocol):
    """Where plans find their device: the simulated bench, or one real port (cli.py hardware)."""

    def find(self, device_id: str) -> Device | None: ...


class Refused(Exception):  # noqa: N818 (a refusal, not an error)
    """An operation the Hub will not do. `code` is stable, `message` is for people."""

    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code
        self.message = message


def rules() -> dict[str, Any]:
    """The limits every plan is checked against, for the page to show.

    The page never enforces them: the checks are in ``build_plan`` and nowhere else.
    """
    return {
        "kinds": list(KINDS),
        "write_kinds": sorted(WRITE_KINDS),
        "plan_ttl_s": PLAN_TTL_S,
        "backup_max_age_s": BACKUP_MAX_AGE_S,
        "flash_size": FLASH_SIZE,
        "app_offset": APP_OFFSET,
        "app_slot_size": APP_SLOT_SIZE,
    }


def canonical(obj: Any) -> str:
    """The one JSON spelling used for digests: sorted keys, no spaces, ASCII."""
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=True)


def sha256_hex(text: str) -> str:
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


@dataclass(frozen=True)
class OperationRequest:
    kind: str
    device_id: str
    image_sha256: str = ""
    image_size: int = 0
    backup_sha256: str = ""
    backup_taken_at: int = 0  # Unix seconds

    _FIELDS = ("kind", "device_id", "image_sha256", "image_size", "backup_sha256", "backup_taken_at")

    @classmethod
    def from_json(cls, data: Mapping[str, Any]) -> OperationRequest:
        unknown = sorted(set(data) - set(cls._FIELDS))
        if unknown:
            raise Refused("bad_request", f"Unknown field(s): {', '.join(unknown)}.")
        str_fields = ("kind", "device_id", "image_sha256", "backup_sha256")
        int_fields = ("image_size", "backup_taken_at")
        for name in str_fields:
            if name in data and not isinstance(data[name], str):
                raise Refused("bad_request", f"{name} must be a string.")
        for name in int_fields:
            value = data.get(name, 0)
            if isinstance(value, bool) or not isinstance(value, int):
                raise Refused("bad_request", f"{name} must be an integer.")
        return cls(
            kind=data.get("kind", ""),
            device_id=data.get("device_id", ""),
            image_sha256=data.get("image_sha256", ""),
            image_size=data.get("image_size", 0),
            backup_sha256=data.get("backup_sha256", ""),
            backup_taken_at=data.get("backup_taken_at", 0),
        )

    def to_json(self) -> dict[str, Any]:
        return {name: getattr(self, name) for name in self._FIELDS}


@dataclass(frozen=True)
class Plan:
    id: str
    phrase: str
    request: OperationRequest
    device: dict[str, str]
    steps: tuple[str, ...]

    def to_json(self) -> dict[str, Any]:
        return {
            "format": PLAN_FORMAT,
            "id": self.id,
            "phrase": self.phrase,
            "request": self.request.to_json(),
            "device": self.device,
            "steps": list(self.steps),
        }


def _check_backup(req: OperationRequest, now: float) -> None:
    if not _HEX64.fullmatch(req.backup_sha256):
        raise Refused(
            "backup_required",
            "A write needs the SHA-256 of a backup of this device (64 lowercase hex digits).",
        )
    age = now - req.backup_taken_at
    if req.backup_taken_at <= 0 or age < 0:
        raise Refused("backup_required", "The backup time is missing or in the future.")
    if age > BACKUP_MAX_AGE_S:
        raise Refused(
            "backup_too_old",
            f"The backup is older than {BACKUP_MAX_AGE_S // 3600} hours: take a fresh one first.",
        )


def _steps(req: OperationRequest, device: Device) -> tuple[str, ...]:
    target = f"{device.label} on {device.port}"
    if req.kind == "identify":
        return (
            f"reset {target} into download mode",
            f"ask its flash id: expect {device.flash_size}, manufacturer 0x0b, device 0x4018",
            "restart it into its own firmware; nothing is read or written",
        )
    if req.kind == "backup":
        return (
            f"check that {target} is an {device.chip} with {device.flash_size} of flash",
            f"read {FLASH_SIZE} bytes from 0x0 into a new file",
            "read a second time and compare the two SHA-256",
            "keep the file outside the repository, with its SHA-256",
            "restart it into its own firmware",
        )
    common = (
        f"check that {target} is an {device.chip} with {device.flash_size} of flash",
        f"check the backup {req.backup_sha256[:12]}… of this device",
    )
    if req.kind == "flash_app":
        return (
            *common,
            f"write the app image ({req.image_size} bytes, SHA-256 {req.image_sha256[:12]}…) "
            f"at {APP_OFFSET:#x} only",
            "verify the written region against the image digest",
            "restart the device into its firmware",
        )
    return (
        *common,
        f"write the whole-flash image ({req.image_size} bytes, SHA-256 {req.image_sha256[:12]}…) " "from 0x0",
        "verify every region against the image digest",
        "restart the device into its firmware",
    )


def build_plan(req: OperationRequest, device: Device | None, now: float) -> Plan:
    """Validate a request against a device and return its deterministic plan."""
    if req.kind not in KINDS:
        raise Refused(
            "unknown_operation",
            "Only identify, backup, restore and flash_app exist. Erase and eFuse operations "
            "are not available in Pocket Hub.",
        )
    if device is None:
        raise Refused("no_device", f"No device with id {req.device_id!r} is connected.")
    if device.mode == "busy":
        raise Refused("port_busy", "Another program holds this device's port: close it first.")
    if req.kind in READ_KINDS:
        if req.image_sha256 or req.image_size or req.backup_sha256 or req.backup_taken_at:
            raise Refused("bad_request", "A read takes no image and no earlier backup.")
    else:
        if not _HEX64.fullmatch(req.image_sha256):
            raise Refused("bad_image", "The image SHA-256 must be 64 lowercase hex digits.")
        if req.kind == "flash_app" and not 0 < req.image_size <= APP_SLOT_SIZE:
            raise Refused("bad_image", f"An app image is 1 to {APP_SLOT_SIZE} bytes (the size of app0).")
        if req.kind == "restore" and req.image_size != FLASH_SIZE:
            raise Refused("bad_image", f"A restore image is exactly {FLASH_SIZE} bytes.")
        _check_backup(req, now)

    device_part = {"id": device.id, "chip": device.chip, "flash_size": device.flash_size}
    steps = _steps(req, device)
    body = {
        "format": PLAN_FORMAT,
        "request": req.to_json(),
        "device": device_part,
        "steps": list(steps),
    }
    plan_id = sha256_hex(canonical(body))
    phrase = f"{VERBS[req.kind]} {device.id} {plan_id[:4]}"
    return Plan(id=plan_id, phrase=phrase, request=req, device=device_part, steps=steps)


@dataclass(frozen=True)
class ExecutionResult:
    executed: bool
    code: str
    message: str
    would_run: tuple[str, ...]

    def to_json(self) -> dict[str, Any]:
        return {
            "executed": self.executed,
            "code": self.code,
            "message": self.message,
            "would_run": list(self.would_run),
        }


class Executor(Protocol):
    def run(self, plan: Plan) -> ExecutionResult: ...


class DryRunExecutor:
    """The only executor in this version: it never touches hardware."""

    def run(self, plan: Plan) -> ExecutionResult:
        return ExecutionResult(
            executed=False,
            code="hardware_disabled",
            message="Hardware actions are disabled in this version of Pocket Hub. "
            "Nothing was sent to the device. Dry run: these steps would run.",
            would_run=plan.steps,
        )


class Journal:
    """Append-only, hash-chained. Each entry's hash covers the previous hash."""

    def __init__(self) -> None:
        self._entries: list[dict[str, Any]] = []
        self._lock = threading.Lock()  # the page's plans and the backup jobs share one journal

    def append(self, at: float, event: str, plan_id: str, code: str, detail: str) -> None:
        with self._lock:
            self._append(at, event, plan_id, code, detail)

    def _append(self, at: float, event: str, plan_id: str, code: str, detail: str) -> None:
        prev = self._entries[-1]["hash"] if self._entries else _GENESIS
        entry: dict[str, Any] = {
            "seq": len(self._entries) + 1,
            "at": int(at),
            "event": event,
            "plan_id": plan_id,
            "code": code,
            "detail": detail,
            "prev": prev,
        }
        entry["hash"] = sha256_hex(prev + canonical(entry))
        self._entries.append(entry)

    def entries(self) -> list[dict[str, Any]]:
        with self._lock:
            return [dict(e) for e in self._entries]

    @staticmethod
    def verify(entries: list[dict[str, Any]]) -> bool:
        prev = _GENESIS
        for index, entry in enumerate(entries, start=1):
            body = {k: v for k, v in entry.items() if k != "hash"}
            if body.get("seq") != index or body.get("prev") != prev:
                return False
            if sha256_hex(prev + canonical(body)) != entry.get("hash"):
                return False
            prev = entry["hash"]
        return True


@dataclass
class _Pending:
    plan: Plan
    expires_at: float
    confirmed: bool = False


@dataclass
class OperationsService:
    """Plans, confirmations and the journal, behind one lock."""

    source: DeviceSource
    executor: Executor = field(default_factory=DryRunExecutor)
    clock: Clock = time.time
    journal: Journal = field(default_factory=Journal)
    _pending: dict[str, _Pending] = field(default_factory=dict)
    _lock: threading.Lock = field(default_factory=threading.Lock)

    def _refuse(self, now: float, plan_id: str, err: Refused) -> Refused:
        self.journal.append(now, "refused", plan_id, err.code, err.message)
        return err

    def plan(self, req: OperationRequest) -> tuple[Plan, float]:
        with self._lock:
            now = self.clock()
            try:
                plan = build_plan(req, self.source.find(req.device_id), now)
            except Refused as err:
                raise self._refuse(now, "", err) from None
            expires_at = now + PLAN_TTL_S
            self._pending[plan.id] = _Pending(plan=plan, expires_at=expires_at)
            self.journal.append(now, "planned", plan.id, "ok", plan.phrase)
            return plan, expires_at

    def _live(self, plan_id: str, now: float) -> _Pending:
        pending = self._pending.get(plan_id)
        if pending is None:
            raise self._refuse(now, plan_id, Refused("unknown_plan", "No such plan: make a new one."))
        if now >= pending.expires_at:
            del self._pending[plan_id]
            raise self._refuse(
                now, plan_id, Refused("plan_expired", "This plan has expired: make a new one.")
            )
        return pending

    def confirm(self, plan_id: str, phrase: str) -> None:
        with self._lock:
            now = self.clock()
            pending = self._live(plan_id, now)
            if phrase.strip() != pending.plan.phrase:
                raise self._refuse(
                    now,
                    plan_id,
                    Refused("wrong_phrase", "The phrase does not match: type it exactly as shown."),
                )
            pending.confirmed = True
            self.journal.append(now, "confirmed", plan_id, "ok", "")

    def execute(self, plan_id: str) -> ExecutionResult:
        with self._lock:
            now = self.clock()
            pending = self._live(plan_id, now)
            if not pending.confirmed:
                raise self._refuse(
                    now, plan_id, Refused("not_confirmed", "Confirm the plan with its phrase first.")
                )
            plan = pending.plan
            del self._pending[plan_id]  # one attempt per plan
            try:
                # The device and the backup are checked again at the last moment.
                again = build_plan(plan.request, self.source.find(plan.request.device_id), now)
            except Refused as err:
                raise self._refuse(now, plan_id, err) from None
            if again.id != plan.id:
                raise self._refuse(
                    now,
                    plan_id,
                    Refused("device_changed", "The device changed since the plan: make a new one."),
                )
            result = self.executor.run(plan)
            event = "executed" if result.executed else "dry_run"
            self.journal.append(now, event, plan_id, result.code, result.message)
            return result
