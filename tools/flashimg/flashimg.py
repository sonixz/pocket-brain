#!/usr/bin/env python3
"""Offline, read-only inspection of ESP32-S3 full-flash dumps and app images.

Pocket Brain uses this before any write to the X4 Pro. It only ever reads
files on disk: it never opens a serial port and never talks to a device.

Subcommands:
  inspect DUMP           partition table, image headers, otadata, NVS summary
  diff DUMP_A DUMP_B     which 4 KiB blocks differ, in which partition, and
                         which NVS keys moved (names only)
  check-app DUMP APP     can APP be written at the boot slot of DUMP, keeping
                         DUMP's bootloader and partition table?

Privacy: NVS values, file contents and Wi-Fi or Bluetooth data are never
printed. NVS key names are printed by `diff` and by `inspect --nvs-keys` only.
SHA-256 of a dump is printed only with --hash, for the owner's own terminal:
never paste it into a public place.

Stdlib only. Run with `python3 -I`.
"""
from __future__ import annotations

import argparse
import hashlib
import struct
import sys
import zlib
from dataclasses import dataclass

SECTOR = 0x1000
PTABLE_OFF = 0x8000
PTABLE_LEN = 0xC00
CHIP_IDS = {0: "ESP32", 2: "ESP32-S2", 5: "ESP32-C3", 9: "ESP32-S3", 12: "ESP32-C2", 13: "ESP32-C6"}
MODES = {0: "QIO", 1: "QOUT", 2: "DIO", 3: "DOUT"}
SIZES = {0: "1MB", 1: "2MB", 2: "4MB", 3: "8MB", 4: "16MB", 5: "32MB", 6: "64MB", 7: "128MB"}
FREQS = {0: "40m", 1: "26m", 2: "20m", 0xF: "80m"}
APP_DESC_MAGIC = 0xABCD5432
OTA_STATES = {0: "NEW", 1: "PENDING_VERIFY", 2: "VALID", 3: "INVALID", 4: "ABORTED", 0xFFFFFFFF: "UNDEFINED"}
NVS_PAGE_STATES = {0xFFFFFFFF: "EMPTY", 0xFFFFFFFE: "ACTIVE", 0xFFFFFFFC: "FULL", 0xFFFFFFF8: "FREEING"}
NVS_TYPES = {0x01: "u8", 0x11: "i8", 0x02: "u16", 0x12: "i16", 0x04: "u32", 0x14: "i32", 0x08: "u64",
             0x18: "i64", 0x21: "str", 0x41: "blob", 0x42: "blob_data", 0x48: "blob_idx"}


@dataclass(frozen=True)
class Partition:
    name: str
    type: int
    subtype: int
    offset: int
    size: int
    flags: int

    @property
    def end(self) -> int:
        return self.offset + self.size


@dataclass(frozen=True)
class ImageHeader:
    segments: int
    mode: int
    size_code: int
    freq_code: int
    chip_id: int
    min_rev: int
    max_rev: int
    hash_appended: bool


@dataclass(frozen=True)
class AppDesc:
    secure_version: int
    version: str
    project: str
    idf: str
    efuse_blk_min: int
    efuse_blk_max: int
    mmu_page: int


def cstr(raw: bytes) -> str:
    return raw.split(b"\0", 1)[0].decode("utf-8", errors="replace")


def parse_partitions(dump: bytes) -> tuple[list[Partition], bool | None]:
    """Returns the partitions and whether the table's MD5 matches (None: no MD5 entry)."""
    parts: list[Partition] = []
    table = dump[PTABLE_OFF:PTABLE_OFF + PTABLE_LEN]
    for i in range(0, len(table), 32):
        entry = table[i:i + 32]
        if entry[:2] == b"\xaa\x50":
            ptype, sub, off, size = struct.unpack("<BBII", entry[2:12])
            flags = struct.unpack("<I", entry[28:32])[0]
            parts.append(Partition(cstr(entry[12:28]), ptype, sub, off, size, flags))
        elif entry[:2] == b"\xeb\xeb":
            return parts, hashlib.md5(table[:i]).digest() == entry[16:32]
        else:
            break
    return parts, None


def parse_image_header(data: bytes, off: int) -> ImageHeader | None:
    h = data[off:off + 24]
    if len(h) < 24 or h[0] != 0xE9:
        return None
    return ImageHeader(segments=h[1], mode=h[2], size_code=h[3] >> 4, freq_code=h[3] & 0xF,
                       chip_id=struct.unpack("<H", h[12:14])[0],
                       min_rev=struct.unpack("<H", h[15:17])[0], max_rev=struct.unpack("<H", h[17:19])[0],
                       hash_appended=h[23] == 1)


def parse_app_desc(data: bytes, off: int) -> AppDesc | None:
    p = off + 24 + 8  # image header, then the first segment header
    if len(data) < p + 184 or struct.unpack("<I", data[p:p + 4])[0] != APP_DESC_MAGIC:
        return None
    blk_min, blk_max = struct.unpack("<HH", data[p + 176:p + 180])
    return AppDesc(secure_version=struct.unpack("<I", data[p + 4:p + 8])[0], version=cstr(data[p + 16:p + 48]),
                   project=cstr(data[p + 48:p + 80]), idf=cstr(data[p + 112:p + 144]),
                   efuse_blk_min=blk_min, efuse_blk_max=blk_max, mmu_page=data[p + 180])


def parse_bootloader_idf(data: bytes) -> str | None:
    p = 24 + 8
    if len(data) < p + 40 or data[p] != 0x50:  # esp_bootloader_desc_t magic byte
        return None
    return cstr(data[p + 8:p + 40])


def otadata_entries(dump: bytes, parts: list[Partition]) -> list[tuple[int, str]] | None:
    """(seq, state) of each valid otadata entry, or None without an otadata partition."""
    ota = next((p for p in parts if p.type == 1 and p.subtype == 0), None)
    if ota is None:
        return None
    out = []
    for k in range(2):
        e = dump[ota.offset + k * SECTOR:ota.offset + k * SECTOR + 32]
        seq = struct.unpack("<I", e[:4])[0]
        if seq in (0, 0xFFFFFFFF):
            continue
        crc_ok = struct.unpack("<I", e[28:32])[0] == crc32_le(0xFFFFFFFF, e[:4])
        state = struct.unpack("<I", e[24:28])[0]
        out.append((seq, OTA_STATES.get(state, hex(state)) + ("" if crc_ok else " (bad CRC)")))
    return out


def crc32_le(crc: int, data: bytes) -> int:
    """ESP-ROM esp_rom_crc32_le, as used for otadata: same convention as zlib.crc32(data, crc)."""
    return zlib.crc32(data, crc)


def boot_slot(dump: bytes, parts: list[Partition]) -> Partition | None:
    apps = [p for p in parts if p.type == 0]
    otas = sorted((p for p in apps if 0x10 <= p.subtype <= 0x1F), key=lambda p: p.subtype)
    entries = [e for e in (otadata_entries(dump, parts) or []) if not e[1].startswith(("INVALID", "ABORTED"))
               and "bad CRC" not in e[1]]
    if otas and entries:
        seq = max(e[0] for e in entries)
        return otas[(seq - 1) % len(otas)]
    factory = next((p for p in apps if p.subtype == 0x00), None)
    return factory or (otas[0] if otas else None)


def region_of(off: int, parts: list[Partition]) -> str:
    if off < PTABLE_OFF:
        return "bootloader"
    if off < PTABLE_OFF + SECTOR:
        return "partition-table"
    for p in parts:
        if p.offset <= off < p.end:
            return p.name
    return "unallocated"


def nvs_pages(dump: bytes, part: Partition):
    """Yields (offset, state, seq, entries); entries = [(index, ns, key, type, span)] of written items."""
    for off in range(part.offset, part.end, SECTOR):
        page = dump[off:off + SECTOR]
        state, seq = struct.unpack("<II", page[:8])
        bitmap = page[32:64]
        entries = []
        i = 0
        while i < 126:
            s = (bitmap[i // 4] >> ((i % 4) * 2)) & 3
            e = page[64 + i * 32:96 + i * 32]
            if s == 2:
                span = max(e[2], 1)
                entries.append((i, e[0], cstr(e[8:24]), e[1], span, e[24]))
                i += span
            else:
                i += 1
        yield off, NVS_PAGE_STATES.get(state, hex(state)), seq, entries


def nvs_namespaces(dump: bytes, part: Partition) -> dict[int, str]:
    names = {}
    for _, _, _, entries in nvs_pages(dump, part):
        for _, ns, key, _, _, data0 in entries:
            if ns == 0:
                names[data0] = key
    return names


def read(path: str) -> bytes:
    with open(path, "rb") as f:
        return f.read()


def describe_header(label: str, h: ImageHeader | None) -> str:
    if h is None:
        return f"{label}: no image (magic 0xE9 missing)"
    return (f"{label}: chip={CHIP_IDS.get(h.chip_id, h.chip_id)} mode={MODES.get(h.mode, h.mode)} "
            f"size={SIZES.get(h.size_code, h.size_code)} freq={FREQS.get(h.freq_code, h.freq_code)} "
            f"segments={h.segments} chip_rev={h.min_rev}..{h.max_rev} sha256_appended={h.hash_appended}")


def describe_desc(d: AppDesc | None) -> str:
    if d is None:
        return "    no app descriptor"
    return (f"    project={d.project} version={d.version} idf={d.idf} secure_version={d.secure_version} "
            f"efuse_blk_rev={d.efuse_blk_min}..{d.efuse_blk_max} mmu_page_log2={d.mmu_page}")


def cmd_inspect(args) -> int:
    dump = read(args.dump)
    print(f"file: {args.dump}  bytes={len(dump)} ({len(dump) // (1024 * 1024)} MiB)")
    if args.hash:
        print(f"sha256: {hashlib.sha256(dump).hexdigest()}  (private: do not publish)")
    parts, md5_ok = parse_partitions(dump)
    print(f"partition table @0x{PTABLE_OFF:X}: {len(parts)} entries, md5 "
          f"{'ok' if md5_ok else 'MISSING' if md5_ok is None else 'MISMATCH'}")
    for p in parts:
        erased = set(dump[p.offset:p.end]) == {0xFF}
        print(f"  {p.name:<12} type=0x{p.type:02x} sub=0x{p.subtype:02x} off=0x{p.offset:06x} "
              f"size=0x{p.size:06x} end=0x{p.end:06x}{'  (erased)' if erased else ''}")
    print(describe_header("bootloader @0x0", parse_image_header(dump, 0)))
    idf = parse_bootloader_idf(dump)
    print(f"    bootloader idf={idf}" if idf else "    no bootloader descriptor")
    for p in (q for q in parts if q.type == 0):
        h = parse_image_header(dump, p.offset)
        print(describe_header(f"{p.name} @0x{p.offset:X}", h))
        if h:
            print(describe_desc(parse_app_desc(dump, p.offset)))
    ota = otadata_entries(dump, parts)
    if ota is not None:
        print("otadata: " + (", ".join(f"seq={s} state={st}" for s, st in ota) or "no entry (boots first app)"))
    slot = boot_slot(dump, parts)
    print(f"boot slot: {slot.name} @0x{slot.offset:X}" if slot else "boot slot: none found")
    for p in (q for q in parts if q.type == 1 and q.subtype == 2):
        names = nvs_namespaces(dump, p)
        print(f"nvs '{p.name}': namespaces {sorted(names.values())}")
        for off, state, seq, entries in nvs_pages(dump, p):
            print(f"  page 0x{off:06x} {state:<7} seq={'-' if seq == 0xFFFFFFFF else seq} items={len(entries)}")
            if args.nvs_keys:
                for i, ns, key, t, span, _ in entries:
                    if ns:
                        print(f"    [{i:3}] {names.get(ns, ns)}/{key} {NVS_TYPES.get(t, hex(t))} span={span}")
    return 0


def cmd_diff(args) -> int:
    a, b = read(args.a), read(args.b)
    if len(a) != len(b):
        print(f"sizes differ: {len(a)} vs {len(b)}")
        return 2
    pa, _ = parse_partitions(a)
    pb, _ = parse_partitions(b)
    if a[PTABLE_OFF:PTABLE_OFF + SECTOR] != b[PTABLE_OFF:PTABLE_OFF + SECTOR]:
        print("partition tables differ: regions below follow the first dump's table")
    blocks = [o for o in range(0, len(a), SECTOR) if a[o:o + SECTOR] != b[o:o + SECTOR]]
    if not blocks:
        print("identical")
        return 0
    print(f"{len(blocks)} block(s) of 4 KiB differ:")
    for o in blocks:
        x, y = a[o:o + SECTOR], b[o:o + SECTOR]
        n = sum(1 for i in range(SECTOR) if x[i] != y[i])
        tag = " (erased in A)" if x == b"\xff" * SECTOR else " (erased in B)" if y == b"\xff" * SECTOR else ""
        print(f"  0x{o:06x} {region_of(o, pa):<16} {n:4} bytes{tag}")
    touched = sorted({region_of(o, pa) for o in blocks})
    same = [p.name for p in pa if p.name not in touched]
    print(f"regions with differences: {', '.join(touched)}")
    fixed = [r for r in ("bootloader", "partition-table") if r not in touched]
    print(f"regions identical: {', '.join(fixed + same) or 'none'}")
    for p in (q for q in pa if q.type == 1 and q.subtype == 2 and q.name in touched):
        na, nb = nvs_namespaces(a, p), nvs_namespaces(b, p)
        ka = {(na.get(ns, ns), key, i, off) for off, _, _, ents in nvs_pages(a, p) for i, ns, key, _, _, _ in ents if ns}
        kb = {(nb.get(ns, ns), key, i, off) for off, _, _, ents in nvs_pages(b, p) for i, ns, key, _, _, _ in ents if ns}
        moved = sorted({f"{k[0]}/{k[1]}" for k in ka ^ kb})
        print(f"nvs '{p.name}': items rewritten or moved (names only): {', '.join(moved) or 'none'}")
    return 1


def cmd_check_app(args) -> int:
    dump, app = read(args.dump), read(args.app)
    parts, md5_ok = parse_partitions(dump)
    results: list[tuple[str, str, str]] = []

    def check(ok: bool, name: str, detail: str, warn: bool = False):
        results.append(("PASS" if ok else "WARN" if warn else "FAIL", name, detail))

    boot = parse_image_header(dump, 0)
    ah = parse_image_header(app, 0)
    desc = parse_app_desc(app, 0)
    slot = boot_slot(dump, parts)
    check(md5_ok is True, "partition table", "md5 ok" if md5_ok else "md5 missing or wrong")
    check(boot is not None, "bootloader image", "present at 0x0" if boot else "no image at 0x0")
    check(ah is not None, "app image", "magic 0xE9" if ah else "not an ESP image")
    check(desc is not None, "app descriptor", f"{desc.project} {desc.version} idf {desc.idf}" if desc else "missing")
    check(slot is not None and slot.offset == args.offset, "boot slot",
          f"{slot.name} @0x{slot.offset:X}, write offset 0x{args.offset:X}" if slot else "none")
    if boot and ah:
        check(ah.chip_id == boot.chip_id, "chip", f"app {CHIP_IDS.get(ah.chip_id)} / bootloader {CHIP_IDS.get(boot.chip_id)}")
        check(ah.mode == boot.mode, "flash mode", f"app {MODES.get(ah.mode)} / bootloader {MODES.get(boot.mode)}", warn=True)
        check(ah.size_code <= boot.size_code, "flash size", f"app {SIZES.get(ah.size_code)} / bootloader {SIZES.get(boot.size_code)}")
        check(ah.min_rev <= args.chip_rev <= ah.max_rev, "chip revision",
              f"chip v{args.chip_rev // 100}.{args.chip_rev % 100} within app {ah.min_rev}..{ah.max_rev}")
    if slot:
        check(len(app) <= slot.size, "fits slot", f"{len(app)} of {slot.size} bytes ({100 * len(app) // slot.size}%)")
        others = [p for p in parts if p is not slot and p.offset < args.offset + len(app) and p.end > args.offset]
        check(not others, "no overlap", "write stays inside the slot" if not others else f"overlaps {[p.name for p in others]}")
    if desc:
        stock = parse_app_desc(dump, slot.offset) if slot else None
        if stock:
            check(desc.efuse_blk_min <= stock.efuse_blk_max and stock.efuse_blk_min <= desc.efuse_blk_max,
                  "efuse block revision", f"app {desc.efuse_blk_min}..{desc.efuse_blk_max} / stock "
                  f"{stock.efuse_blk_min}..{stock.efuse_blk_max}", warn=True)
            check(desc.mmu_page == stock.mmu_page, "mmu page size", f"app {desc.mmu_page} / stock {stock.mmu_page}", warn=True)
        check(desc.secure_version == 0, "secure version", f"{desc.secure_version} (anti-rollback unused)", warn=True)
    bl_idf = parse_bootloader_idf(dump)
    if desc and bl_idf:
        same_major = bl_idf.lstrip("v").split(".")[0] == desc.idf.lstrip("v").split(".")[0]
        check(same_major, "ESP-IDF major", f"bootloader {bl_idf} / app {desc.idf}"
              + ("" if same_major else ": not proven by this tool, see docs/pre-flash-readiness.md"), warn=True)
    for status, name, detail in results:
        print(f"{status}  {name:<20} {detail}")
    fails = sum(1 for r in results if r[0] == "FAIL")
    warns = sum(1 for r in results if r[0] == "WARN")
    print(f"result: {'FAIL' if fails else 'PASS'} ({fails} fail, {warns} warning)")
    return 1 if fails else 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("inspect")
    p.add_argument("dump")
    p.add_argument("--hash", action="store_true", help="print the dump's SHA-256 (private)")
    p.add_argument("--nvs-keys", action="store_true", help="list NVS key names (never values)")
    p.set_defaults(func=cmd_inspect)
    p = sub.add_parser("diff")
    p.add_argument("a")
    p.add_argument("b")
    p.set_defaults(func=cmd_diff)
    p = sub.add_parser("check-app")
    p.add_argument("dump")
    p.add_argument("app")
    p.add_argument("--offset", type=lambda s: int(s, 0), default=0x10000)
    p.add_argument("--chip-rev", type=int, default=2, help="chip revision x100, e.g. 2 for v0.2")
    p.set_defaults(func=cmd_check_app)
    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
