#!/usr/bin/env python3
"""Tests for tools/flashimg/flashimg.py on synthetic images (no real dump needed)."""
import contextlib
import hashlib
import io
import os
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools", "flashimg"))
import flashimg  # noqa: E402

DUMP_SIZE = 0x200000  # 2 MiB keeps the tests fast; the tool does not assume 16 MiB


def image(chip=9, mode=2, size_code=4, desc=None, length=0x400):
    h = bytearray(b"\xff" * length)
    h[0:24] = bytes(24)
    h[0], h[1], h[2], h[3] = 0xE9, 1, mode, (size_code << 4) | 0xF
    h[12:14] = struct.pack("<H", chip)
    h[15:17] = struct.pack("<H", 0)
    h[17:19] = struct.pack("<H", 99)
    h[23] = 1
    if desc is not None:
        h[32:32 + len(desc)] = desc
    return bytes(h)


def app_desc(project=b"demo", idf=b"v5.5.5", blk=(0, 199), mmu=16):
    d = bytearray(256)
    d[0:4] = struct.pack("<I", flashimg.APP_DESC_MAGIC)
    d[16:16 + 3] = b"1.0"
    d[48:48 + len(project)] = project
    d[112:112 + len(idf)] = idf
    d[176:180] = struct.pack("<HH", *blk)
    d[180] = mmu
    return bytes(d)


def boot_desc(idf=b"v6.1"):
    d = bytearray(48)
    d[0] = 0x50
    d[8:8 + len(idf)] = idf
    return bytes(d)


def ptable(entries):
    raw = b"".join(struct.pack("<2sBBII16sI", b"\xaa\x50", t, s, o, z, n.encode(), 0) for n, t, s, o, z in entries)
    raw += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(raw).digest()
    return raw


def nvs_page(seq, items):
    """items: list of (ns, key, type, data8). Namespace entries use ns=0, type u8, data[0]=index."""
    page = bytearray(b"\xff" * 0x1000)
    page[0:8] = struct.pack("<II", 0xFFFFFFFE, seq)
    page[8] = 0xFE
    bitmap = bytearray(b"\xff" * 32)
    for i, (ns, key, typ, data) in enumerate(items):
        e = bytearray(32)
        e[0], e[1], e[2], e[3] = ns, typ, 1, 0xFF
        e[8:8 + len(key)] = key
        e[24:32] = data
        page[64 + i * 32:96 + i * 32] = e
        bitmap[i // 4] &= ~(1 << ((i % 4) * 2)) & 0xFF  # 0b10 = written
    page[32:64] = bitmap
    return page


PARTS = [("nvs", 1, 2, 0x9000, 0x5000), ("otadata", 1, 0, 0xE000, 0x2000),
         ("app0", 0, 0x10, 0x10000, 0x80000), ("app1", 0, 0x11, 0x90000, 0x80000),
         ("data", 1, 0x83, 0x110000, 0x10000)]


def make_dump(boot_key=b"boot_last", seq=1):
    d = bytearray(b"\xff" * DUMP_SIZE)
    d[0:0x400] = image(desc=boot_desc())
    t = ptable(PARTS)
    d[0x8000:0x8000 + len(t)] = t
    page = nvs_page(0, [(0, b"fw", 0x01, bytes([1]) + b"\xff" * 7), (1, boot_key, 0x01, b"\x01" + b"\xff" * 7)])
    d[0x9000:0xA000] = page
    ota = struct.pack("<I", seq) + b"\xff" * 20 + struct.pack("<I", 2) + struct.pack("<I", zlib.crc32(struct.pack("<I", seq), 0xFFFFFFFF))
    d[0xE000:0xE020] = ota
    d[0x10000:0x10400] = image(desc=app_desc(idf=b"v6.1"))
    return bytes(d)


class FlashImgTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def write(self, name, data):
        path = os.path.join(self.tmp.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def run_tool(self, *argv):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = flashimg.main(list(argv))
        return rc, out.getvalue()

    def test_partition_table_and_boot_slot(self):
        dump = make_dump()
        parts, md5_ok = flashimg.parse_partitions(dump)
        self.assertTrue(md5_ok)
        self.assertEqual([p.name for p in parts], ["nvs", "otadata", "app0", "app1", "data"])
        self.assertEqual(flashimg.boot_slot(dump, parts).name, "app0")
        self.assertEqual(flashimg.otadata_entries(dump, parts), [(1, "VALID")])

    def test_otadata_seq2_selects_app1(self):
        dump = make_dump(seq=2)
        parts, _ = flashimg.parse_partitions(dump)
        self.assertEqual(flashimg.boot_slot(dump, parts).name, "app1")

    def test_corrupt_partition_table_md5(self):
        dump = bytearray(make_dump())
        dump[0x8000 + 20] ^= 0x01
        _, md5_ok = flashimg.parse_partitions(bytes(dump))
        self.assertFalse(md5_ok)

    def test_inspect_never_prints_values_or_hash_by_default(self):
        path = self.write("a.bin", make_dump())
        rc, out = self.run_tool("inspect", path)
        self.assertEqual(rc, 0)
        self.assertIn("boot slot: app0 @0x10000", out)
        self.assertIn("bootloader idf=v6.1", out)
        self.assertNotIn("sha256:", out)
        self.assertNotIn("boot_last", out)  # key names only with --nvs-keys
        rc, out = self.run_tool("inspect", path, "--nvs-keys", "--hash")
        self.assertIn("fw/boot_last", out)
        self.assertIn("sha256:", out)

    def test_diff_identical_and_nvs_change(self):
        a = self.write("a.bin", make_dump())
        b = self.write("b.bin", make_dump())
        rc, out = self.run_tool("diff", a, b)
        self.assertEqual((rc, out.strip()), (0, "identical"))
        dump = bytearray(make_dump())
        # Move the key: erase entry 1, write it again as entry 2 (what NVS does on update).
        page = nvs_page(0, [(0, b"fw", 0x01, bytes([1]) + b"\xff" * 7), (1, b"zz", 0x01, b"\x00" * 8),
                            (1, b"boot_last", 0x01, b"\x02" + b"\xff" * 7)])
        page[32] &= ~(0b11 << 2) & 0xFF  # entry 1 erased (00)
        dump[0x9000:0xA000] = page
        c = self.write("c.bin", bytes(dump))
        rc, out = self.run_tool("diff", a, c)
        self.assertEqual(rc, 1)
        self.assertIn("0x009000 nvs", out)
        self.assertIn("fw/boot_last", out)
        self.assertNotIn("\x02", out)

    def test_check_app_pass(self):
        dump = self.write("d.bin", make_dump())
        app = self.write("app.bin", image(desc=app_desc()) + b"\x00" * 0x1000)
        rc, out = self.run_tool("check-app", dump, app)
        self.assertEqual(rc, 0, out)
        self.assertIn("WARN  ESP-IDF major", out)
        self.assertIn("result: PASS", out)

    def test_check_app_fails_on_wrong_chip_and_size(self):
        dump = self.write("d.bin", make_dump())
        wrong_chip = self.write("c3.bin", image(chip=5, desc=app_desc()))
        rc, out = self.run_tool("check-app", dump, wrong_chip)
        self.assertEqual(rc, 1)
        self.assertIn("FAIL  chip", out)
        too_big = self.write("big.bin", image(desc=app_desc()) + b"\x00" * 0x80000)
        rc, out = self.run_tool("check-app", dump, too_big)
        self.assertEqual(rc, 1)
        self.assertIn("FAIL  fits slot", out)

    def test_check_app_fails_on_wrong_offset(self):
        dump = self.write("d.bin", make_dump())
        app = self.write("app.bin", image(desc=app_desc()))
        rc, out = self.run_tool("check-app", dump, app, "--offset", "0x90000")
        self.assertEqual(rc, 1)
        self.assertIn("FAIL  boot slot", out)


if __name__ == "__main__":
    unittest.main(verbosity=1)
