#!/usr/bin/env python3
"""Tests for tools/pbexchange/pbexchange.py and the example files of the exchange format.

The verdicts of test/fixtures/exchange/expected.json are the contract: this reference
tool must reach every one of them, and so must the page of the portal (its own test
reads the same file).
"""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pbexchange"))
import make_fixtures  # noqa: E402
import pbexchange as px  # noqa: E402

FIXTURES = ROOT / "test" / "fixtures" / "exchange"
STAMP = "2026-12-17T09:05:00-05:00"
NOTES = {
    "Projects/plan.md": b"# Plan\nShip the portal.\n",
    "Inbox/idea.md": b"An idea.\n",
    "Resources/café.md": "# Café\n".encode("utf-8"),
    "Resources/empty.md": b"",
}


def has_compressed_entry(data: bytes) -> bool:
    """True when the central directory of a ZIP lists an entry packed with deflate (method 8)."""
    at = data.find(b"PK\x01\x02")
    while at != -1 and at + 12 <= len(data):
        if int.from_bytes(data[at + 10 : at + 12], "little") == 8:
            return True
        at = data.find(b"PK\x01\x02", at + 4)
    return False


def unpacked(data: bytes) -> dict:
    """Each entry of a ZIP with its verdict and its unpacked bytes."""
    return {entry.name: px.zip_read(data, entry, px.MAX_NOTE_BYTES * 8) for entry in px.zip_entries(data)}


def verdicts(report):
    """A report without its free-text messages: what the contract fixes."""
    plain = {key: value for key, value in report.items() if key != "message"}
    if "notes" in plain:
        plain["notes"] = [{k: v for k, v in note.items() if k != "message"} for note in plain["notes"]]
    return plain


class ExampleFiles(unittest.TestCase):
    def test_every_example_gets_its_expected_verdicts(self):
        expected = json.loads((FIXTURES / "expected.json").read_text(encoding="utf-8"))
        self.assertEqual(expected["format"], px.FORMAT)
        self.assertGreaterEqual(len(expected["files"]), 20)
        for name, want in expected["files"].items():
            with self.subTest(name):
                report, contents = px.read_archive((FIXTURES / name).read_bytes())
                self.assertEqual(verdicts(report), want)
                accepted = [note["path"] for note in report.get("notes", []) if note["verdict"] == "ok"]
                self.assertEqual(sorted(contents), sorted(accepted))
                for note in report.get("notes", []):
                    if note["verdict"] == "ok":
                        self.assertEqual(px.sha256_hex(contents[note["path"]]), note["sha256"])

    def test_no_example_file_is_missing_or_extra(self):
        expected = json.loads((FIXTURES / "expected.json").read_text(encoding="utf-8"))
        on_disk = {p.name for p in FIXTURES.iterdir()} - {"expected.json", "paths.json"}
        self.assertEqual(on_disk, set(expected["files"]))

    def test_the_committed_files_are_what_the_generator_writes(self):
        with tempfile.TemporaryDirectory() as folder:
            with contextlib.redirect_stdout(io.StringIO()):
                make_fixtures.main([folder])
            for file in sorted(Path(folder).iterdir()):
                with self.subTest(file.name):
                    made, kept = file.read_bytes(), (FIXTURES / file.name).read_bytes()
                    if made != kept and has_compressed_entry(kept):
                        # A compressed entry holds what zlib made of the text, and another zlib
                        # (zlib-ng, for one) packs the same text into other bytes. Such a file
                        # must then hold the same things, entry by entry, once unpacked.
                        self.assertEqual(unpacked(made), unpacked(kept))
                        self.assertEqual(px.read_archive(made), px.read_archive(kept))
                    else:
                        self.assertEqual(made, kept)

    def test_a_file_packed_by_another_zlib_is_still_the_same_example(self):
        """The comparison above must tell a repacked example from a changed one."""
        kept = (FIXTURES / "good-deflated.zip").read_bytes()
        self.assertTrue(has_compressed_entry(kept))
        self.assertFalse(has_compressed_entry((FIXTURES / "good-stored.zip").read_bytes()))
        notes = px.read_archive(kept)[1]
        repacked = px.write_archive(notes, exported_at=STAMP, deflate=True)
        self.assertEqual(unpacked(repacked).keys(), unpacked(kept).keys())
        changed = dict(notes)
        changed["Projects/plan.md"] = changed["Projects/plan.md"] + b"One more line.\n"
        self.assertNotEqual(unpacked(px.write_archive(changed, exported_at=STAMP, deflate=True)), unpacked(repacked))

    def test_the_three_good_examples_hold_the_same_notes(self):
        first = None
        for name in ("good-stored.zip", "good-deflated.zip", "good-bundle.json"):
            report, contents = px.read_archive((FIXTURES / name).read_bytes())
            self.assertTrue(px.all_ok(report), name)
            self.assertEqual(len(contents), 5)
            first = first or contents
            self.assertEqual(contents, first)

    def test_python_zipfile_reads_the_good_archives(self):
        # An independent ZIP reader agrees: an export opens in ordinary tools.
        for name in ("good-stored.zip", "good-deflated.zip"):
            with zipfile.ZipFile(FIXTURES / name) as archive:
                self.assertIsNone(archive.testzip())
                names = archive.namelist()
                self.assertEqual(names[0], px.MANIFEST_NAME)
                manifest = json.loads(archive.read(px.MANIFEST_NAME))
                self.assertEqual(manifest["format"], px.FORMAT)
                for note in manifest["notes"]:
                    data = archive.read(note["path"])
                    self.assertEqual(len(data), note["size"])
                    self.assertEqual(px.sha256_hex(data), note["sha256"])
                self.assertIn("Resources/café.md", names)

    def test_refused_examples_never_give_bytes_for_a_refused_note(self):
        for name in ("bad-hash.zip", "damaged.zip", "bad-paths.zip", "too-large.zip", "unsupported.zip", "bad-bundle.json"):
            report, contents = px.read_archive((FIXTURES / name).read_bytes())
            refused = {note["path"] for note in report["notes"] if note["verdict"] != "ok"}
            accepted = {note["path"] for note in report["notes"] if note["verdict"] == "ok"}
            self.assertTrue(refused, name)
            self.assertEqual(set(contents), accepted, name)
            self.assertFalse(px.all_ok(report), name)


class Paths(unittest.TestCase):
    def test_the_path_table(self):
        table = json.loads((FIXTURES / "paths.json").read_text(encoding="utf-8"))["paths"]
        self.assertGreaterEqual(len(table), 30)
        for line in table:
            with self.subTest(line["path"]):
                self.assertEqual(px.path_error(line["path"]) == "", line["ok"])

    def test_case_folding_is_ascii_only(self):
        self.assertEqual(px.fold("Inbox/IDEA.md"), px.fold("inbox/idea.MD"))
        self.assertNotEqual(px.fold("Resources/É.md"), px.fold("Resources/é.md"))


class RoundTrip(unittest.TestCase):
    def test_archive_and_bundle_give_the_notes_back_byte_for_byte(self):
        for deflate in (False, True):
            data = px.write_archive(NOTES, exported_at=STAMP, deflate=deflate)
            report, contents = px.read_archive(data)
            self.assertTrue(px.all_ok(report))
            self.assertTrue(report["manifest"] and report["complete"])
            self.assertEqual(contents, NOTES)
        report, contents = px.read_archive(px.write_bundle(NOTES, exported_at=STAMP))
        self.assertTrue(px.all_ok(report))
        self.assertEqual(contents, NOTES)

    def test_writing_is_deterministic(self):
        self.assertEqual(px.write_archive(NOTES, exported_at=STAMP), px.write_archive(dict(reversed(list(NOTES.items()))), exported_at=STAMP))
        self.assertEqual(px.write_bundle(NOTES, exported_at=STAMP), px.write_bundle(NOTES, exported_at=STAMP))

    def test_skipped_notes_make_the_export_incomplete(self):
        data = px.write_archive(NOTES, [{"path": "Resources/huge.md", "reason": "too_large"}], exported_at=STAMP)
        report, _ = px.read_archive(data)
        self.assertFalse(report["complete"])
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            manifest = json.loads(archive.read(px.MANIFEST_NAME))
        self.assertEqual(manifest["skipped"], [{"path": "Resources/huge.md", "reason": "too_large"}])
        self.assertIs(manifest["complete"], False)

    def test_a_zip_made_by_another_tool_is_read(self):
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as archive:
            for path, content in NOTES.items():
                archive.writestr(path, content)
            archive.writestr("Thumbs.db", b"junk")
            archive.writestr("Inbox/photo.png", b"\x89PNG")
        report, contents = px.read_archive(buffer.getvalue())
        self.assertEqual(report["archive"], "ok")
        self.assertFalse(report["manifest"])
        self.assertEqual(contents, NOTES)
        self.assertEqual(sorted(report["ignored"]), ["Inbox/photo.png", "Thumbs.db"])

    def test_a_zip_with_data_descriptors_is_read(self):
        # Streamed ZIPs put sizes after the data; the directory still has them.
        buffer = io.BytesIO()

        class Unseekable(io.RawIOBase):
            def writable(self):
                return True

            def write(self, data):
                return buffer.write(data)

        with zipfile.ZipFile(Unseekable(), "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("Inbox/idea.md", NOTES["Inbox/idea.md"])
        report, contents = px.read_archive(buffer.getvalue())
        self.assertTrue(px.all_ok(report))
        self.assertEqual(contents, {"Inbox/idea.md": NOTES["Inbox/idea.md"]})

    def test_every_cut_of_a_good_archive_is_refused_or_judged_without_crashing(self):
        data = px.write_archive(NOTES, exported_at=STAMP, deflate=True)
        for cut in range(0, len(data), 7):
            report, contents = px.read_archive(data[:cut])
            self.assertNotEqual(report["archive"], "ok", cut)
            self.assertEqual(contents, {})

    def test_flipped_bytes_never_pass_as_the_exported_note(self):
        data = bytearray(px.write_archive(NOTES, exported_at=STAMP))
        for at in range(0, len(data), 3):
            changed = bytearray(data)
            changed[at] ^= 0x55
            report, contents = px.read_archive(bytes(changed))
            for path, content in contents.items():
                # Whatever is accepted is vouched for by a manifest: either the true
                # bytes, or bytes a changed manifest names (the flip was in the manifest).
                if path in NOTES and content != NOTES[path]:
                    self.fail(f"byte {at}: {path} accepted with other bytes")


class Folders(unittest.TestCase):
    def test_pack_reads_only_notes_and_says_what_it_left_out(self):
        with tempfile.TemporaryDirectory() as folder:
            card = Path(folder)
            for path, content in NOTES.items():
                (card / path).parent.mkdir(parents=True, exist_ok=True)
                (card / path).write_bytes(content)
            (card / ".pocketbrain" / "history" / "Projects").mkdir(parents=True)
            (card / ".pocketbrain" / "history" / "Projects" / "plan.aaaaaaaaaaaa.md").write_bytes(b"old\n")
            (card / "Inbox" / "photo.png").write_bytes(b"\x89PNG")
            (card / "Inbox" / ".hidden.md").write_bytes(b"x")
            (card / "Resources" / "latin.md").write_bytes("é".encode("latin-1"))
            (card / "Resources" / "huge.md").write_bytes(b"a" * (px.MAX_NOTE_BYTES + 1))
            (card / "books").mkdir()
            (card / "books" / "novel.md").write_bytes(b"not in the notebook\n")
            notes, skipped = px.read_card(card)
            self.assertEqual(notes, NOTES)
            self.assertEqual(skipped, [{"path": "Resources/huge.md", "reason": "too_large"}, {"path": "Resources/latin.md", "reason": "not_text"}])

    def test_unpack_never_overwrites(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder)
            (target / "Inbox").mkdir()
            (target / "Inbox" / "idea.md").write_bytes(b"mine, do not touch\n")
            (target / "Projects").mkdir()
            (target / "Projects" / "plan.md").write_bytes(NOTES["Projects/plan.md"])
            results = {line["path"]: line["result"] for line in px.unpack(NOTES, target)}
            self.assertEqual(results["Inbox/idea.md"], "exists")
            self.assertEqual(results["Projects/plan.md"], "same")
            self.assertEqual(results["Resources/café.md"], "written")
            self.assertEqual((target / "Inbox" / "idea.md").read_bytes(), b"mine, do not touch\n")
            self.assertEqual((target / "Resources" / "café.md").read_bytes(), NOTES["Resources/café.md"])

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as folder:
            card = Path(folder) / "card"
            for path, content in NOTES.items():
                (card / path).parent.mkdir(parents=True, exist_ok=True)
                (card / path).write_bytes(content)
            out = io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                for name in ("export.zip", "export.json"):
                    archive = Path(folder) / name
                    self.assertEqual(px.main(["pack", str(card), "-o", str(archive), "--exported-at", STAMP]), 0)
                    self.assertEqual(px.main(["check", str(archive)]), 0)
                    self.assertEqual(px.main(["list", str(archive)]), 0)
                    copy = Path(folder) / ("copy-" + name)
                    self.assertEqual(px.main(["unpack", str(archive), str(copy)]), 0)
                    for path, content in NOTES.items():
                        self.assertEqual((copy / path).read_bytes(), content)
                    self.assertEqual(px.main(["unpack", str(archive), str(copy)]), 0)  # all "same"
                self.assertEqual(px.main(["check", str(FIXTURES / "bad-hash.zip")]), 1)
                self.assertEqual(px.main(["check", str(FIXTURES / "cut.zip")]), 1)
                self.assertEqual(px.main(["list", str(FIXTURES / "not-an-archive.zip")]), 1)
                refused = Path(folder) / "refused"
                self.assertEqual(px.main(["unpack", str(FIXTURES / "bad-paths.zip"), str(refused)]), 1)
            # Nothing was written outside the target folder, and only the accepted note inside it.
            written = sorted(p.relative_to(refused).as_posix() for p in refused.rglob("*") if p.is_file())
            self.assertEqual(written, ["Inbox/idea.md"])
            self.assertFalse((Path(folder) / "escape.md").exists())


if __name__ == "__main__":
    os.chdir(ROOT)
    unittest.main(verbosity=1)
