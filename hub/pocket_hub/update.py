"""The update assistant: from the firmware a reader runs to a verified release, every precheck named.

It answers one question: may a plan to write this release to this reader be made? It reads only
what the Hub already holds (a simulated device, the verified releases on this computer, the backup
digest the owner gives) and returns every check, passed or not, in a fixed order. When all pass it
returns the ``flash_app`` request the owner can turn into a plan; the plan still needs its phrase,
and the only executor is the dry run.

A real reader's firmware is « not read » in this version (the Hub opens no port), so the upgrade
path check cannot pass for a real port: that is on purpose.
"""

from __future__ import annotations

import re
from typing import Any

from .devices import Device
from .operations import BACKUP_MAX_AGE_S, FLASH_SIZE

_RELEASE_IN_TEXT = re.compile(r"\bRC ?([0-9]+(?:\.[0-9]+)?)\b", re.IGNORECASE)
_HEX64 = re.compile(r"[0-9a-f]{64}")
CHECK_IDS = (
    "device",
    "running",
    "hardware",
    "release_verified",
    "release_compatible",
    "upgrade_path",
    "not_same",
    "backup",
)


def release_of(firmware: str) -> str:
    """« Pocket Brain RC5 (0.6.0) » -> « rc5 ». Empty when the text names no release."""
    match = _RELEASE_IN_TEXT.search(firmware or "")
    return f"rc{match.group(1)}" if match else ""


def prechecks(
    device: Device | None,
    release: dict[str, Any] | None,
    backup_sha256: str,
    backup_taken_at: int,
    now: float,
) -> dict[str, Any]:
    checks: list[dict[str, Any]] = []

    def check(check_id: str, ok: bool, found: str) -> None:
        checks.append({"id": check_id, "ok": bool(ok), "found": found})

    check("device", device is not None, device.label if device else "no such device")
    running = device is not None and device.mode == "app"
    check("running", running, device.status if device else "-")
    hardware_ok = device is not None and device.chip == "ESP32-S3" and device.flash_size == "16MB"
    check("hardware", hardware_ok, f"{device.chip}, {device.flash_size}" if device else "-")
    verified = release is not None and "problem" not in release
    check(
        "release_verified",
        verified,
        release.get("problem", "verified") if release else "not on this computer",
    )
    compatible = verified and release is not None and bool(release.get("compatible"))
    check("release_compatible", compatible, "X4 Pro" if compatible else "not for this reader")
    current = release_of(device.firmware) if running and device is not None else ""
    allowed = list(release.get("upgrade_from", [])) if release else []
    check("upgrade_path", bool(current) and current in allowed, current or "not read")
    target = str(release.get("tag", "")) if release else ""
    check("not_same", bool(current) and current != target, f"{current or '?'} -> {target or '?'}")
    age = now - backup_taken_at
    fresh = bool(_HEX64.fullmatch(backup_sha256)) and backup_taken_at > 0 and 0 <= age <= BACKUP_MAX_AGE_S
    check("backup", fresh, "fresh" if fresh else "missing or older than 24 h")

    ready = all(c["ok"] for c in checks)
    out: dict[str, Any] = {
        "checks": checks,
        "ready": ready,
        "from": current,
        "to": target,
        "simulated_device": True,
        "full_flash_bytes": FLASH_SIZE,
    }
    if ready and device is not None and release is not None:
        out["request"] = {
            "kind": "flash_app",
            "device_id": device.id,
            "image_sha256": release["image_sha256"],
            "image_size": release["image_bytes"],
            "backup_sha256": backup_sha256,
            "backup_taken_at": backup_taken_at,
        }
    return out
