#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Pocket Brain exchange format, version 1: reference reader, writer and checker.

The format is described in docs/exchange-format.md. This file is its reference
implementation: standard library only, no network, no device. The portal's page
(lib/pb_portal/web/portal.html) implements the same rules in the browser, and the
example files of test/fixtures/exchange/ hold the verdicts both must reach.

    pbexchange.py check   <archive>              verdict for every note, as JSON; exit 1 on any refusal
    pbexchange.py list    <archive>              paths and sizes
    pbexchange.py pack    <card folder> -o <out> a .zip archive, or a .json bundle
    pbexchange.py unpack  <archive> <folder>     write the accepted notes; never overwrites

An archive is a ZIP file or a JSON bundle. Nothing here ever talks to a reader.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path

FORMAT = "pocket-brain-export/1"
MANIFEST_NAME = "pocket-brain-export.json"
FOLDERS = ("Inbox", "Projects", "Areas", "Resources", "Archives")

# Limits a reader of the format applies before it trusts anything in the file.
MAX_NOTE_BYTES = 262_144  # the largest note the reader's portal reads
MAX_NOTES = 4_000  # the most notes the reader lists
MAX_ENTRIES = 10_000  # files in one ZIP
MAX_MANIFEST_BYTES = 2 * 1024 * 1024
MAX_PATH_BYTES = 240
MAX_NAME_BYTES = 64
MAX_DEPTH = 6
FORBIDDEN = set('<>:"|?*')

EOCD = b"PK\x05\x06"
CENTRAL = b"PK\x01\x02"
LOCAL = b"PK\x03\x04"


def path_error(path: str) -> str:
    """'' when `path` is a note path the reader accepts (pb::validate_note_path), else why."""
    raw = path.encode("utf-8", "surrogatepass")
    if not raw:
        return "path is empty"
    if len(raw) > MAX_PATH_BYTES:
        return "path is too long"
    if path.startswith("/"):
        return "path must be relative to the card root"
    if "\\" in path:
        return "path must use '/' as separator"
    names = path.split("/")
    for depth, name in enumerate(names, start=1):
        if name == "":
            return "path has an empty segment"
        if name in (".", ".."):
            return "path must not contain '.' or '..'"
        if name.startswith("."):
            return "hidden files and folders are not notes"
        if len(name.encode("utf-8", "surrogatepass")) > MAX_NAME_BYTES:
            return "a file or folder name is too long"
        if any(ord(c) < 0x20 or ord(c) == 0x7F or c in FORBIDDEN for c in name):
            return "path contains a character not allowed on the card"
        if name.endswith(".") or name.endswith(" "):
            return "a name ends with a dot or a space"
        if depth > MAX_DEPTH:
            return "path is nested too deeply"
    if names[0] not in FOLDERS or len(names) < 2:
        return "path must start with Inbox, Projects, Areas, Resources or Archives"
    if not (names[-1].endswith(".md") or names[-1].endswith(".json")):
        return "notes end with .md or .json"
    return ""


def looks_like_note(name: str) -> bool:
    return name.endswith(".md") or name.endswith(".json")


def fold(path: str) -> str:
    """Two paths that differ only by ASCII case are one file on the reader's FAT card."""
    return "".join(chr(ord(c) + 32) if "A" <= c <= "Z" else c for c in path)


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def is_utf8(data: bytes) -> bool:
    try:
        data.decode("utf-8", "strict")
    except UnicodeDecodeError:
        return False
    return True


class ArchiveError(Exception):
    """The file as a whole cannot be read as an archive. `code` is the verdict."""

    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code


# ---- ZIP, read with the rules of the format and nothing more ---------------------


class ZipEntry:
    def __init__(self, name: str, flags: int, method: int, crc: int, packed: int, size: int, offset: int) -> None:
        self.name = name
        self.flags = flags
        self.method = method
        self.crc = crc
        self.packed = packed
        self.size = size
        self.offset = offset


def zip_entries(data: bytes) -> list[ZipEntry]:
    """The central directory of a single-disk ZIP without ZIP64."""
    at = data.rfind(EOCD, max(0, len(data) - 65_557))
    if at < 0 or at + 22 > len(data):
        raise ArchiveError("not_an_archive", "no ZIP directory was found")
    disk, cd_disk, here, total, cd_size, cd_offset, _comment = struct.unpack_from("<HHHHIIH", data, at + 4)
    if disk != 0 or cd_disk != 0 or here != total:
        raise ArchiveError("unsupported_archive", "the ZIP spans several disks")
    if total == 0xFFFF or cd_size == 0xFFFFFFFF or cd_offset == 0xFFFFFFFF:
        raise ArchiveError("unsupported_archive", "ZIP64 archives are not supported")
    if total > MAX_ENTRIES:
        raise ArchiveError("too_many_entries", f"more than {MAX_ENTRIES} files")
    if cd_offset + cd_size > at:
        raise ArchiveError("not_an_archive", "the ZIP directory is cut")
    entries = []
    pos = cd_offset
    for _ in range(total):
        if data[pos : pos + 4] != CENTRAL or pos + 46 > at:
            raise ArchiveError("not_an_archive", "the ZIP directory is damaged")
        flags, method = struct.unpack_from("<HH", data, pos + 8)
        crc, packed, size, name_len, extra_len, comment_len = struct.unpack_from("<IIIHHH", data, pos + 16)
        offset = struct.unpack_from("<I", data, pos + 42)[0]
        raw_name = data[pos + 46 : pos + 46 + name_len]
        if len(raw_name) != name_len:
            raise ArchiveError("not_an_archive", "the ZIP directory is damaged")
        if packed == 0xFFFFFFFF or size == 0xFFFFFFFF or offset == 0xFFFFFFFF:
            raise ArchiveError("unsupported_archive", "ZIP64 archives are not supported")
        # Names are UTF-8. A name that is not becomes one no note path can equal.
        try:
            name = raw_name.decode("utf-8", "strict")
        except UnicodeDecodeError:
            name = raw_name.decode("latin-1") + "\x00"
        entries.append(ZipEntry(name, flags, method, crc, packed, size, offset))
        pos += 46 + name_len + extra_len + comment_len
    return entries


def zip_read(data: bytes, entry: ZipEntry, limit: int) -> tuple[str, bytes]:
    """('ok', bytes) or (verdict, b'') for one entry; never returns more than `limit` + 1 bytes."""
    if entry.flags & 0x1:
        return "unsupported", b""
    if entry.method not in (0, 8):
        return "unsupported", b""
    if entry.size > limit:
        return "too_large", b""
    pos = entry.offset
    if data[pos : pos + 4] != LOCAL or pos + 30 > len(data):
        return "damaged", b""
    name_len, extra_len = struct.unpack_from("<HH", data, pos + 26)
    start = pos + 30 + name_len + extra_len
    packed = data[start : start + entry.packed]
    if len(packed) != entry.packed:
        return "damaged", b""
    if entry.method == 0:
        content = packed
    else:
        inflater = zlib.decompressobj(-15)
        try:
            content = inflater.decompress(packed, limit + 1)
        except zlib.error:
            return "damaged", b""
        if len(content) > limit:
            return "too_large", b""
        if not inflater.eof or inflater.unused_data or inflater.unconsumed_tail:
            return "damaged", b""
    if len(content) != entry.size or (zlib.crc32(content) & 0xFFFFFFFF) != entry.crc:
        return "damaged", b""
    return "ok", content


# ---- Reading an archive --------------------------------------------------------


def _manifest(text: bytes) -> dict:
    if len(text) > MAX_MANIFEST_BYTES:
        raise ArchiveError("bad_manifest", "the manifest is too large")
    try:
        manifest = json.loads(text.decode("utf-8", "strict"), parse_constant=_not_json)
    except (UnicodeDecodeError, ValueError, RecursionError) as error:
        raise ArchiveError("bad_manifest", "the manifest is not JSON") from error
    if not isinstance(manifest, dict) or manifest.get("format") != FORMAT:
        raise ArchiveError("bad_manifest", f'the manifest does not say "format": "{FORMAT}"')
    notes = manifest.get("notes")
    if not isinstance(notes, list) or not isinstance(manifest.get("complete"), bool):
        raise ArchiveError("bad_manifest", 'the manifest needs "complete" and a "notes" list')
    if len(notes) > MAX_NOTES:
        raise ArchiveError("too_many_entries", f"more than {MAX_NOTES} notes")
    for note in notes:
        if (
            not isinstance(note, dict)
            or not isinstance(note.get("path"), str)
            or not _whole_number(note.get("size"))
            or not isinstance(note.get("sha256"), str)
            or ("content" in note and not isinstance(note["content"], str))
        ):
            raise ArchiveError("bad_manifest", "every note needs a path, a size and a sha256")
    return manifest


def _not_json(name: str) -> None:
    raise ValueError(f"{name} is not JSON")


def _whole_number(value: object) -> bool:
    """A JSON number with a whole value: 25 and 25.0 are the same number to every JSON reader."""
    if isinstance(value, bool):
        return False
    return isinstance(value, int) or (isinstance(value, float) and value.is_integer())


def _judge(path: str, size: int | None, sha256: str | None, verdict: str, content: bytes) -> dict:
    """One line of the report. `size` and `sha256` are what the manifest says, when there is one."""
    note: dict = {"path": path, "verdict": verdict}
    if verdict == "ok":
        if not is_utf8(content):
            note["verdict"] = "not_text"
        elif size is not None and size != len(content):
            note["verdict"] = "size_mismatch"
        elif sha256 is not None and sha256 != sha256_hex(content):
            note["verdict"] = "hash_mismatch"
    if note["verdict"] == "ok":
        note["size"] = len(content)
        note["sha256"] = sha256_hex(content)
    return note


def read_archive(data: bytes) -> tuple[dict, dict[str, bytes]]:
    """The report on an archive, and the bytes of every note whose verdict is 'ok'."""
    report: dict = {"archive": "ok", "container": "", "manifest": False, "complete": False, "notes": [], "ignored": []}
    contents: dict[str, bytes] = {}
    try:
        if data[:2] == b"PK":
            report["container"] = "zip"
            _read_zip(data, report, contents)
        elif data.lstrip()[:1] == b"{":
            report["container"] = "json"
            _read_bundle(data, report, contents)
        else:
            raise ArchiveError("not_an_archive", "neither a ZIP file nor a JSON bundle")
    except ArchiveError as error:
        return {"archive": error.code, "message": str(error), "container": report["container"]}, {}
    return report, contents


def _read_zip(data: bytes, report: dict, contents: dict[str, bytes]) -> None:
    entries = [e for e in zip_entries(data) if not e.name.endswith("/")]
    by_name: dict[str, list[ZipEntry]] = {}
    for entry in entries:
        by_name.setdefault(entry.name, []).append(entry)
    listed = by_name.get(MANIFEST_NAME)
    if listed is None:
        # A plain ZIP of a card: every note-like file is judged on its own; nothing vouches for it.
        seen: set[str] = set()
        for entry in entries:
            if not looks_like_note(entry.name):
                report["ignored"].append(entry.name)
                continue
            report["notes"].append(_zip_note(data, entry.name, None, None, by_name, seen, contents))
        if len(report["notes"]) > MAX_NOTES:
            raise ArchiveError("too_many_entries", f"more than {MAX_NOTES} notes")
        return
    if len(listed) != 1:
        raise ArchiveError("bad_manifest", "the archive holds more than one manifest")
    verdict, text = zip_read(data, listed[0], MAX_MANIFEST_BYTES)
    if verdict != "ok":
        raise ArchiveError("bad_manifest", "the manifest cannot be read")
    manifest = _manifest(text)
    report["manifest"] = True
    report["complete"] = manifest["complete"]
    seen = set()
    wanted = set()
    for note in manifest["notes"]:
        wanted.add(note["path"])
        report["notes"].append(_zip_note(data, note["path"], note["size"], note["sha256"], by_name, seen, contents))
    report["ignored"] = [e.name for e in entries if e.name != MANIFEST_NAME and e.name not in wanted]


def _zip_note(
    data: bytes,
    path: str,
    size: int | None,
    sha256: str | None,
    by_name: dict[str, list[ZipEntry]],
    seen: set[str],
    contents: dict[str, bytes],
) -> dict:
    if path_error(path):
        return {"path": path, "verdict": "bad_path", "message": path_error(path)}
    if fold(path) in seen:
        return {"path": path, "verdict": "duplicate_path"}
    seen.add(fold(path))
    found = by_name.get(path)
    if not found:
        return {"path": path, "verdict": "missing"}
    if len(found) > 1:
        return {"path": path, "verdict": "duplicate_path"}
    verdict, content = zip_read(data, found[0], MAX_NOTE_BYTES)
    note = _judge(path, size, sha256, verdict, content)
    if note["verdict"] == "ok":
        contents[path] = content
    return note


def _read_bundle(data: bytes, report: dict, contents: dict[str, bytes]) -> None:
    manifest = _manifest(data)
    report["manifest"] = True
    report["complete"] = manifest["complete"]
    seen: set[str] = set()
    for item in manifest["notes"]:
        path = item["path"]
        if path_error(path):
            report["notes"].append({"path": path, "verdict": "bad_path", "message": path_error(path)})
            continue
        if fold(path) in seen:
            report["notes"].append({"path": path, "verdict": "duplicate_path"})
            continue
        seen.add(fold(path))
        if "content" not in item:
            report["notes"].append({"path": path, "verdict": "missing"})
            continue
        try:
            content = item["content"].encode("utf-8", "strict")
        except UnicodeEncodeError:  # a lone surrogate: not text
            report["notes"].append({"path": path, "verdict": "not_text"})
            continue
        verdict = "too_large" if len(content) > MAX_NOTE_BYTES else "ok"
        note = _judge(path, item["size"], item["sha256"], verdict, content)
        if note["verdict"] == "ok":
            contents[path] = content
        report["notes"].append(note)


def all_ok(report: dict) -> bool:
    return report.get("archive") == "ok" and all(note["verdict"] == "ok" for note in report["notes"])


# ---- Writing an archive ----------------------------------------------------------


def build_manifest(notes: dict[str, bytes], skipped: list[dict], *, exported_at: str, generator: str) -> dict:
    return {
        "format": FORMAT,
        "exported_at": exported_at,
        "generator": generator,
        "complete": not skipped,
        "notes": [{"path": p, "size": len(notes[p]), "sha256": sha256_hex(notes[p])} for p in sorted(notes)],
        "skipped": skipped,
    }


def _dos_stamp(exported_at: str) -> tuple[int, int]:
    """DOS date and time for the ZIP headers, from "YYYY-MM-DDTHH:MM..."; 1980-01-01 when it is not one."""
    try:
        year, month, day = int(exported_at[0:4]), int(exported_at[5:7]), int(exported_at[8:10])
        hour, minute = int(exported_at[11:13]), int(exported_at[14:16])
        if not (1980 <= year <= 2107 and 1 <= month <= 12 and 1 <= day <= 31 and hour < 24 and minute < 60):
            raise ValueError
    except ValueError:
        return 0, (1 << 5) | 1
    return (hour << 11) | (minute << 5), ((year - 1980) << 9) | (month << 5) | day


def write_zip(files: list[tuple[str, bytes]], *, exported_at: str = "", deflate: bool = False) -> bytes:
    """A ZIP of `files` in the given order: UTF-8 names, no extra field, one fixed date. Deterministic."""
    dos_time, dos_date = _dos_stamp(exported_at)
    body = bytearray()
    central = bytearray()
    for name, content in files:
        raw = name.encode("utf-8")
        flags = 0x0800 if any(b > 0x7F for b in raw) else 0
        if deflate:
            packer = zlib.compressobj(9, zlib.DEFLATED, -15)
            packed = packer.compress(content) + packer.flush()
        else:
            packed = content
        method = 8 if deflate else 0
        crc = zlib.crc32(content) & 0xFFFFFFFF
        offset = len(body)
        head = struct.pack("<HHHHHIIIHH", 20, flags, method, dos_time, dos_date, crc, len(packed), len(content), len(raw), 0)
        body += LOCAL + head + raw + packed
        central += CENTRAL + struct.pack("<H", 20) + head + struct.pack("<HHHII", 0, 0, 0, 0, offset) + raw
    end = EOCD + struct.pack("<HHHHIIH", 0, 0, len(files), len(files), len(central), len(body), 0)
    return bytes(body) + bytes(central) + end


def write_archive(
    notes: dict[str, bytes], skipped: list[dict] | None = None, *, exported_at: str = "", generator: str = "pbexchange", deflate: bool = False
) -> bytes:
    manifest = build_manifest(notes, skipped or [], exported_at=exported_at, generator=generator)
    text = (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    files = [(MANIFEST_NAME, text)] + [(path, notes[path]) for path in sorted(notes)]
    return write_zip(files, exported_at=exported_at, deflate=deflate)


def write_bundle(notes: dict[str, bytes], skipped: list[dict] | None = None, *, exported_at: str = "", generator: str = "pbexchange") -> bytes:
    manifest = build_manifest(notes, skipped or [], exported_at=exported_at, generator=generator)
    for item in manifest["notes"]:
        item["content"] = notes[item["path"]].decode("utf-8", "strict")
    return (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def read_card(folder: Path) -> tuple[dict[str, bytes], list[dict]]:
    """The notes of a card folder (the five PARA folders), and what was left out with the reason."""
    notes: dict[str, bytes] = {}
    skipped: list[dict] = []
    for top in FOLDERS:
        base = folder / top
        if not base.is_dir():
            continue
        for file in sorted(base.rglob("*")):
            if not file.is_file() or file.is_symlink():
                continue
            path = file.relative_to(folder).as_posix()
            if path_error(path):
                continue  # not a note: other types, hidden or temporary files
            content = file.read_bytes()
            if len(content) > MAX_NOTE_BYTES:
                skipped.append({"path": path, "reason": "too_large"})
            elif not is_utf8(content):
                skipped.append({"path": path, "reason": "not_text"})
            else:
                notes[path] = content
    return notes, skipped


def unpack(contents: dict[str, bytes], folder: Path) -> list[dict]:
    """Writes every note under `folder`. A file that exists is left alone and reported."""
    done = []
    for path in sorted(contents):
        target = folder / path
        if target.exists():
            same = target.is_file() and target.read_bytes() == contents[path]
            done.append({"path": path, "result": "same" if same else "exists"})
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        with open(target, "xb") as out:
            out.write(contents[path])
        done.append({"path": path, "result": "written"})
    return done


# ---- Command line ---------------------------------------------------------------


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(prog="pbexchange", description="Pocket Brain exchange format, version 1.")
    commands = parser.add_subparsers(dest="command", required=True)
    for name in ("check", "list"):
        commands.add_parser(name).add_argument("archive", type=Path)
    pack = commands.add_parser("pack")
    pack.add_argument("folder", type=Path)
    pack.add_argument("-o", "--output", type=Path, required=True)
    pack.add_argument("--exported-at", default="")
    pack.add_argument("--deflate", action="store_true")
    out = commands.add_parser("unpack")
    out.add_argument("archive", type=Path)
    out.add_argument("folder", type=Path)
    args = parser.parse_args(argv)

    if args.command == "pack":
        notes, skipped = read_card(args.folder)
        if args.output.suffix == ".json":
            data = write_bundle(notes, skipped, exported_at=args.exported_at)
        else:
            data = write_archive(notes, skipped, exported_at=args.exported_at, deflate=args.deflate)
        args.output.write_bytes(data)
        print(f"{len(notes)} notes, {len(skipped)} left out, {len(data)} bytes -> {args.output}")
        return 0

    report, contents = read_archive(args.archive.read_bytes())
    if args.command == "check":
        print(json.dumps(report, indent=2, ensure_ascii=False))
        return 0 if all_ok(report) else 1
    if report["archive"] != "ok":
        print(f"{report['archive']}: {report.get('message', '')}", file=sys.stderr)
        return 1
    if args.command == "list":
        for note in report["notes"]:
            print(f"{note['verdict']:16} {note.get('size', ''):>8} {note['path']}")
        return 0 if all_ok(report) else 1
    results = unpack(contents, args.folder)
    for line in results:
        print(f"{line['result']:8} {line['path']}")
    refused = [note for note in report["notes"] if note["verdict"] != "ok"]
    for note in refused:
        print(f"refused  {note['path']} ({note['verdict']})", file=sys.stderr)
    return 0 if not refused and all(line["result"] != "exists" for line in results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
