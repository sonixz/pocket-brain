"""Checks on a full-flash backup of an X4 Pro, read from a file on this computer.

The same reading as ``tools/flashimg/flashimg.py`` (Loop 006), reduced to what the update needs and
kept inside the Hub so it works outside the repository:

- the file is exactly 16 MB;
- the partition table at 0x8000 is well formed and its MD5 entry matches;
- an app partition starts at 0x10000, and otadata makes the reader boot **that** slot;
- the app in that slot starts with an ESP32-S3 image header;
- a new app image fits in that slot.

A backup whose reader boots another slot is refused: writing at 0x10000 would then change a slot
that does not run (D-063, Phase 2).
"""

from __future__ import annotations

import hashlib
import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from .firmware import BadRelease, read_image_header
from .operations import APP_OFFSET, FLASH_SIZE

PTABLE_OFF = 0x8000
PTABLE_LEN = 0xC00
SECTOR = 0x1000
OTA_INVALID = (3, 4)  # INVALID, ABORTED


@dataclass(frozen=True)
class Partition:
    name: str
    type: int
    subtype: int
    offset: int
    size: int


def partitions(dump: bytes) -> tuple[list[Partition], bool | None]:
    """The partition table and whether its MD5 entry matches (None: no MD5 entry)."""
    parts: list[Partition] = []
    table = dump[PTABLE_OFF : PTABLE_OFF + PTABLE_LEN]
    for i in range(0, len(table), 32):
        entry = table[i : i + 32]
        if entry[:2] == b"\xaa\x50":
            ptype, sub, off, size = struct.unpack("<BBII", entry[2:12])
            name = entry[12:28].split(b"\0", 1)[0].decode("ascii", errors="replace")
            parts.append(Partition(name, ptype, sub, off, size))
        elif entry[:2] == b"\xeb\xeb":
            return parts, hashlib.md5(table[:i]).digest() == entry[16:32]  # noqa: S324 (the format's own MD5)
        else:
            break
    return parts, None


def boot_slot(dump: bytes, parts: list[Partition]) -> Partition | None:
    """The app partition the bootloader will start, from otadata (ESP-IDF's rule)."""
    apps = [p for p in parts if p.type == 0]
    otas = sorted((p for p in apps if 0x10 <= p.subtype <= 0x1F), key=lambda p: p.subtype)
    ota = next((p for p in parts if p.type == 1 and p.subtype == 0), None)
    seqs = []
    if ota is not None:
        for k in range(2):
            e = dump[ota.offset + k * SECTOR : ota.offset + k * SECTOR + 32]
            if len(e) < 32:
                continue
            seq: int = struct.unpack("<I", e[:4])[0]
            state: int = struct.unpack("<I", e[24:28])[0]
            crc = e[28:32]
            if seq in (0, 0xFFFFFFFF) or state in OTA_INVALID:
                continue
            if struct.unpack("<I", crc)[0] != zlib.crc32(e[:4], 0xFFFFFFFF):
                continue
            seqs.append(seq)
    if otas and seqs:
        return otas[(max(seqs) - 1) % len(otas)]
    factory = next((p for p in apps if p.subtype == 0x00), None)
    return factory or (otas[0] if otas else None)


def check_backup(path: Path, new_image_bytes: int = 0) -> dict[str, Any]:
    """Every check on a backup, passed or not, in a fixed order; `ok` only when all pass."""
    checks: list[dict[str, Any]] = []

    def check(check_id: str, ok: bool, found: str) -> None:
        checks.append({"id": check_id, "ok": bool(ok), "found": found})

    data = path.read_bytes() if path.is_file() and path.stat().st_size == FLASH_SIZE else b""
    check("size", len(data) == FLASH_SIZE, f"{path.stat().st_size if path.is_file() else 0} bytes")
    parts, md5_ok = partitions(data) if data else ([], None)
    check("partition_table", bool(parts) and md5_ok is True, f"{len(parts)} entries, MD5 {md5_ok}")
    app0 = next((p for p in parts if p.type == 0 and p.offset == APP_OFFSET), None)
    check("app_at_0x10000", app0 is not None, app0.name if app0 else "none")
    slot = boot_slot(data, parts) if parts else None
    check(
        "boots_0x10000",
        slot is not None and slot.offset == APP_OFFSET,
        f"{slot.offset:#x}" if slot else "none",
    )
    chip = "none"
    if app0 is not None:
        try:
            chip = read_image_header(data[APP_OFFSET : APP_OFFSET + 512]).chip
        except BadRelease:
            chip = "no app image"
    check("app_is_esp32s3", chip == "esp32s3", chip)
    if new_image_bytes:
        fits = app0 is not None and 0 < new_image_bytes <= app0.size
        check("new_image_fits", fits, f"{new_image_bytes} of {app0.size if app0 else 0} bytes")
    return {
        "checks": checks,
        "ok": all(c["ok"] for c in checks),
        "sha256": hashlib.sha256(data).hexdigest() if data else "",
    }
