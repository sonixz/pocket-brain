#!/usr/bin/env python3
"""Tests of tools/pbportal/embed_page.py: the page, its gzip file and its policy hashes.

Run: python3 -I test/tools/test_embed_page.py
"""
import base64
import gzip
import hashlib
import contextlib
import importlib.util
import io
import random
import re
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("embed_page", ROOT / "tools/pbportal/embed_page.py")
ep = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ep)

PAGE = ROOT / "lib/pb_portal/web/portal.html"
PACKED = ROOT / "lib/pb_portal/web/portal.html.gz"
SMALL = b"<!doctype html><style>b{color:red}</style><p>Hi</p><script>var a = 1;</script>"


def pack(html: bytes, level: int = 9) -> bytes:
    return gzip.compress(html, compresslevel=level, mtime=0)


class CommittedFiles(unittest.TestCase):
    def test_the_committed_gzip_file_is_the_page(self):
        html, packed = PAGE.read_bytes(), PACKED.read_bytes()
        # Unpacked here without the tool, then with it.
        self.assertEqual(gzip.decompress(packed), html)
        info = ep.describe(html, packed)
        self.assertEqual(info["page_bytes"], len(html))
        self.assertEqual(info["gzip_bytes"], len(packed))
        self.assertEqual(info["page_sha256"], hashlib.sha256(html).hexdigest())
        self.assertLess(len(packed), ep.MAX_GZIP_BYTES)

    def test_the_hashes_are_those_of_the_one_script_and_the_one_style(self):
        html = PAGE.read_bytes()
        info = ep.describe(html, PACKED.read_bytes())
        script = re.findall(rb"<script>(.*?)</script>", html, re.S)
        style = re.findall(rb"<style>(.*?)</style>", html, re.S)
        self.assertEqual((len(script), len(style)), (1, 1))
        expect = lambda text: base64.b64encode(hashlib.sha256(text).digest()).decode()
        self.assertEqual(info["script_hash"], expect(script[0]))
        self.assertEqual(info["style_hash"], expect(style[0]))

    def test_the_committed_file_names_no_time_and_no_file(self):
        packed = PACKED.read_bytes()
        self.assertEqual(packed[:4], b"\x1f\x8b\x08\x00")  # deflate, no optional field
        self.assertEqual(packed[4:8], b"\x00\x00\x00\x00")  # no modification time


class Refusals(unittest.TestCase):
    def refused(self, html: bytes, packed: bytes) -> str:
        with self.assertRaises(ep.PageError) as caught:
            ep.describe(html, packed)
        return str(caught.exception)

    def test_a_page_changed_without_its_gzip_file_is_refused(self):
        self.assertIn("not the page", self.refused(SMALL + b" ", pack(SMALL)))
        self.assertIn("not the page", self.refused(SMALL, pack(SMALL.replace(b"Hi", b"Ho"))))

    def test_a_damaged_gzip_file_is_refused(self):
        good = pack(SMALL)
        self.assertIn("cut short", self.refused(SMALL, good[:-5]))
        self.assertIn("after its end", self.refused(SMALL, good + b"\x00"))
        self.assertIn("after its end", self.refused(SMALL, good + good))
        self.assertIn("does not unpack", self.refused(SMALL, b"not gzip at all"))
        flipped = bytearray(good)
        flipped[-6] ^= 0x01  # the stored check sum
        self.assertIn("does not unpack", self.refused(SMALL, bytes(flipped)))

    def test_a_gzip_file_that_unpacks_too_large_is_refused(self):
        huge = b"a" * (ep.MAX_PAGE_BYTES + 1)
        self.assertIn("more than", self.refused(huge, pack(huge)))

    def test_a_gzip_file_over_the_budget_is_refused(self):
        # Text that does not compress below the budget: base64 of fixed pseudo-random bytes.
        noise = random.Random(7).randbytes(ep.MAX_GZIP_BYTES + 4096)
        html = SMALL + b"<!--" + base64.b64encode(noise) + b"-->"
        self.assertGreater(len(pack(html)), ep.MAX_GZIP_BYTES)
        self.assertLess(len(html), ep.MAX_PAGE_BYTES)
        self.assertIn("budget", self.refused(html, pack(html)))

    def test_a_page_the_policy_cannot_cover_is_refused(self):
        two = SMALL + b"<script>var b = 2;</script>"
        self.assertIn("exactly one", self.refused(two, pack(two)))
        none = b"<!doctype html><style>b{}</style><p>Hi</p>"
        self.assertIn("exactly one", self.refused(none, pack(none)))
        attribute = SMALL.replace(b"<script>", b'<script type="module">')
        self.assertIn("bare", self.refused(attribute, pack(attribute)))


class GeneratedSource(unittest.TestCase):
    def test_the_source_carries_the_gzip_bytes_and_the_hashes(self):
        packed = pack(SMALL)
        text = ep.source(SMALL, packed)
        body = text[text.index("const unsigned char kGzip[] = {") : text.index("};")]
        carried = bytes(int(value, 16) for value in re.findall(r"0x([0-9a-f]{2})", body))
        self.assertEqual(carried, packed)
        info = ep.describe(SMALL, packed)
        for key in ("page_sha256", "script_hash", "style_hash"):
            self.assertIn(f'"{info[key]}"', text)
        self.assertIn(f"    {len(SMALL)},", text)
        self.assertTrue(text.isascii())
        self.assertTrue(text.endswith("\n"))

    def test_the_same_page_gives_the_same_source(self):
        html, packed = PAGE.read_bytes(), PACKED.read_bytes()
        self.assertEqual(ep.source(html, packed), ep.source(html, packed))

    def test_another_compressor_gives_a_file_that_is_still_accepted(self):
        # The build never compresses: it carries the committed bytes. A file packed by a
        # different zlib is still the page, and the hashes do not depend on the packing.
        other = pack(SMALL, level=1)
        self.assertEqual(ep.describe(SMALL, other)["script_hash"],
                         ep.describe(SMALL, pack(SMALL))["script_hash"])


class CommandLine(unittest.TestCase):
    def test_gzip_then_check_then_source(self):
        said = io.StringIO()
        with (
            tempfile.TemporaryDirectory() as folder,
            contextlib.redirect_stdout(said),
            contextlib.redirect_stderr(said),
        ):
            page, packed, out = (Path(folder) / n for n in ("p.html", "p.html.gz", "gen/p.cpp"))
            page.write_bytes(SMALL)
            self.assertEqual(ep.main(["gzip", str(page), str(packed)]), 0)
            first = packed.read_bytes()
            self.assertEqual(zlib.decompress(first, 31), SMALL)
            # A second run leaves a file that already is the page untouched.
            packed.write_bytes(pack(SMALL, level=1))
            self.assertEqual(ep.main(["gzip", str(page), str(packed)]), 0)
            self.assertEqual(packed.read_bytes(), pack(SMALL, level=1))
            self.assertEqual(ep.main(["check", str(page), str(packed)]), 0)
            self.assertEqual(ep.main(["source", str(page), str(packed), str(out)]), 0)
            self.assertIn("kEmbeddedPage", out.read_text(encoding="ascii"))
            # The page changes: check and source refuse, and no source is written over.
            before = out.read_bytes()
            page.write_bytes(SMALL + b"<!-- changed -->")
            self.assertEqual(ep.main(["check", str(page), str(packed)]), 1)
            self.assertEqual(ep.main(["source", str(page), str(packed), str(out)]), 1)
            self.assertEqual(out.read_bytes(), before)
            self.assertEqual(ep.main(["nonsense", str(page), str(packed)]), 2)
        self.assertIn("not the page", said.getvalue())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=1)
