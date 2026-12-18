"""The manifest format, the image header, SHA256SUMS and the compatibility checks."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path
from typing import Any, ClassVar

from pocket_hub import firmware
from pocket_hub.firmware import BadRelease, parse_manifest, read_image_header, verify_folder

from .fakes_firmware import fake_image, manifest_for, release_files, sha, write_release


class ManifestTests(unittest.TestCase):
    def test_a_good_manifest_reads(self) -> None:
        image = fake_image()
        m = parse_manifest(json.dumps(manifest_for(image)).encode())
        self.assertEqual(
            (m.tag, m.version, m.image_bytes, m.image_sha256), ("rc6", "0.7.0", len(image), sha(image))
        )
        self.assertEqual(m.app_offset, 0x10000)
        self.assertTrue(firmware.is_compatible(firmware.compatibility(m)))

    def test_it_round_trips(self) -> None:
        m = parse_manifest(json.dumps(manifest_for(fake_image())).encode())
        self.assertEqual(parse_manifest(json.dumps(m.to_json()).encode()), m)

    def refuses(self, code: str, **override: Any) -> None:
        data = manifest_for(fake_image(), **override)
        with self.assertRaises(BadRelease) as ctx:
            parse_manifest(json.dumps(data).encode())
        self.assertEqual(ctx.exception.code, code, ctx.exception.message)

    def test_unknown_format_refused(self) -> None:
        self.refuses("unknown_format", format="pocket-brain-firmware/2")

    def test_missing_or_wrong_fields_refused(self) -> None:
        self.refuses("bad_manifest", tag="RC6 with spaces")
        self.refuses("bad_manifest", version="six")
        self.refuses("bad_manifest", pocket_brain_commit="abc")
        self.refuses(
            "bad_manifest", image={"file": "other.bin", "bytes": 1, "sha256": "0" * 64, "offset": "0x10000"}
        )
        self.refuses("bad_manifest", upgrade_from=["../etc"])
        self.refuses("bad_manifest", files=[])

    def test_a_field_this_hub_does_not_know_is_refused(self) -> None:
        # Loop 023: found by tampering with a copy of the real RC6 folder; it used to be ignored.
        for where in ("", "image", "hardware", "install", "files"):
            with self.subTest(where=where):
                data = manifest_for(fake_image())
                part = data if where == "" else data[where][0] if where == "files" else data[where]
                part["flash_bootloader"] = True
                with self.assertRaises(BadRelease) as ctx:
                    parse_manifest(json.dumps(data).encode())
                self.assertIn("flash_bootloader: unknown field", ctx.exception.message)

    def test_image_and_files_must_agree(self) -> None:
        self.refuses("bad_manifest", files=[{"name": "firmware.bin", "bytes": 1, "sha256": "0" * 64}])

    def test_image_offset_must_be_the_app_offset(self) -> None:
        image = fake_image()
        data = manifest_for(image)
        data["image"]["offset"] = "0x0"
        with self.assertRaises(BadRelease):
            parse_manifest(json.dumps(data).encode())

    def test_not_json_and_too_large_refused(self) -> None:
        for raw in (b"not json", b"[]", b"{" + b" " * (70 * 1024) + b"}"):
            with self.assertRaises(BadRelease):
                parse_manifest(raw)


class CompatibilityTests(unittest.TestCase):
    def checks(self, **hardware: object) -> dict[str, bool]:
        data = manifest_for(fake_image())
        data["hardware"].update(hardware)
        m = parse_manifest(json.dumps(data).encode())
        return {c["id"]: c["ok"] for c in firmware.compatibility(m)}

    def test_every_check_is_reported(self) -> None:
        self.assertEqual(list(self.checks()), ["board", "chip", "flash", "offset", "fits", "method", "keeps"])

    def test_another_board_chip_or_flash_fails(self) -> None:
        self.assertFalse(self.checks(board="xteink-x4")["board"])
        self.assertFalse(self.checks(chip="esp32c3")["chip"])
        self.assertFalse(self.checks(flash_bytes=4 * 1024 * 1024)["flash"])

    def test_an_image_larger_than_the_slot_fails(self) -> None:
        image = fake_image()
        data = manifest_for(image)
        data["image"]["bytes"] = data["files"][0]["bytes"] = 6553601
        m = parse_manifest(json.dumps(data).encode())
        self.assertFalse({c["id"]: c["ok"] for c in firmware.compatibility(m)}["fits"])

    def test_a_manifest_that_claims_a_bigger_slot_does_not_widen_it(self) -> None:
        image = fake_image()
        data = manifest_for(image)
        data["hardware"]["app_max_bytes"] = 8 * 1024 * 1024
        data["image"]["bytes"] = data["files"][0]["bytes"] = 7 * 1024 * 1024
        m = parse_manifest(json.dumps(data).encode())
        self.assertFalse({c["id"]: c["ok"] for c in firmware.compatibility(m)}["fits"])

    def test_a_full_flash_method_fails(self) -> None:
        data = manifest_for(fake_image())
        data["install"] = {"method": "full-flash", "keeps": []}
        m = parse_manifest(json.dumps(data).encode())
        ok = {c["id"]: c["ok"] for c in firmware.compatibility(m)}
        self.assertFalse(ok["method"])
        self.assertFalse(ok["keeps"])


class ImageHeaderTests(unittest.TestCase):
    def test_reads_chip_and_description(self) -> None:
        info = read_image_header(fake_image(version="abc123")[:512])
        self.assertEqual((info.chip, info.version, info.idf), ("esp32s3", "abc123", "v5.5.5"))

    def test_another_chip_is_named(self) -> None:
        self.assertEqual(read_image_header(fake_image(chip_id=5)[:512]).chip, "esp32c3")

    def test_not_an_image_refused(self) -> None:
        for raw in (b"", b"PK\x03\x04" + bytes(600), fake_image(magic=0x00)):
            with self.assertRaises(BadRelease) as ctx:
                read_image_header(raw[:512])
            self.assertEqual(ctx.exception.code, "not_an_app_image")

    def test_a_bootloader_or_data_without_app_description_refused(self) -> None:
        raw = bytearray(fake_image())
        raw[32:36] = b"\0\0\0\0"
        with self.assertRaises(BadRelease):
            read_image_header(bytes(raw[:512]))


class SumsTests(unittest.TestCase):
    def test_reads_both_spellings(self) -> None:
        sums = firmware.parse_sums(f"{'a' * 64}  firmware.bin\n{'b' * 64} *other.tar.gz\n".encode())
        self.assertEqual(sums, {"firmware.bin": "a" * 64, "other.tar.gz": "b" * 64})

    def test_odd_lines_refused(self) -> None:
        for raw in (b"hello\n", f"{'a' * 64}  ../firmware.bin\n".encode(), f"{'A' * 64}  x\n".encode()):
            with self.assertRaises(BadRelease):
                firmware.parse_sums(raw)


class FolderTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def test_a_good_folder_verifies(self) -> None:
        folder = write_release(self.root / "rc6", release_files())
        checked = verify_folder(folder)
        self.assertTrue(checked.to_json()["compatible"])
        self.assertEqual(checked.image.chip, "esp32s3")

    def bad(self, code: str, files: dict[str, bytes]) -> None:
        folder = write_release(self.root / code, files)
        with self.assertRaises(BadRelease) as ctx:
            verify_folder(folder)
        self.assertEqual(ctx.exception.code, code, ctx.exception.message)

    def test_one_changed_byte_is_seen(self) -> None:
        files = release_files()
        image = bytearray(files["firmware.bin"])
        image[-1] ^= 1
        files["firmware.bin"] = bytes(image)
        # SHA256SUMS still names the old digest and so does the manifest: the image is what changed.
        self.bad("digest_mismatch", files)

    def test_sums_and_manifest_must_agree(self) -> None:
        files = release_files()
        files["SHA256SUMS"] = f"{'0' * 64}  firmware.bin\n".encode()
        self.bad("sums_mismatch", files)

    def test_a_changed_manifest_is_seen_by_sums(self) -> None:
        files = release_files()
        files["pocket-brain-firmware.json"] = files["pocket-brain-firmware.json"].replace(
            b'"0.7.0"', b'"0.7.1"'
        )
        self.bad("sums_mismatch", files)

    def test_size_is_checked(self) -> None:
        files = release_files()
        files["firmware.bin"] = files["firmware.bin"] + b"\0"
        self.bad("size_mismatch", files)

    def test_missing_files(self) -> None:
        files = release_files()
        self.bad("no_manifest", {k: v for k, v in files.items() if k != "pocket-brain-firmware.json"})
        self.bad("no_sums", {k: v for k, v in files.items() if k != "SHA256SUMS"})
        self.bad("no_image", {k: v for k, v in files.items() if k != "firmware.bin"})

    def test_an_image_of_another_chip_is_verified_but_not_compatible(self) -> None:
        folder = write_release(self.root / "c3", release_files(fake_image(chip_id=5)))
        checked = verify_folder(folder)
        self.assertFalse(checked.to_json()["compatible"])
        self.assertIn(
            {"id": "image_chip", "ok": False, "expected": "esp32s3", "found": "esp32c3"}, checked.checks
        )


class BuildManifestTests(unittest.TestCase):
    """What ``firmware/release.sh`` runs: a manifest from a release folder's own files."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        (self.folder / "firmware.bin").write_bytes(fake_image())
        (self.folder / "firmware.elf").write_bytes(b"\x7fELF fake")
        (self.folder / "build-info.json").write_text(
            json.dumps(
                {"pocket_brain_commit": "1" * 40, "pocket_brain_dirty": False, "crosspoint_commit": "2" * 40}
            )
        )

    def test_writes_a_manifest_that_verifies_once_sums_exist(self) -> None:
        m = firmware.build_manifest(self.folder, "rc6", "0.7.0", ("rc5",))
        firmware.write_manifest(self.folder, m)
        names = sorted(p.name for p in self.folder.iterdir())
        sums = "".join(f"{sha((self.folder / n).read_bytes())}  {n}\n" for n in names)
        (self.folder / "SHA256SUMS").write_text(sums)
        checked = verify_folder(self.folder)
        self.assertEqual(checked.manifest.upgrade_from, ("rc5",))
        self.assertEqual([f[0] for f in m.files], ["build-info.json", "firmware.bin", "firmware.elf"])

    def test_a_dirty_build_gets_no_manifest(self) -> None:
        (self.folder / "build-info.json").write_text(json.dumps({"pocket_brain_dirty": True}))
        with self.assertRaises(BadRelease) as ctx:
            firmware.build_manifest(self.folder, "rc6", "0.7.0")
        self.assertEqual(ctx.exception.code, "dirty_build")

    def test_an_image_for_another_chip_gets_no_manifest(self) -> None:
        (self.folder / "firmware.bin").write_bytes(fake_image(chip_id=5))
        with self.assertRaises(BadRelease) as ctx:
            firmware.build_manifest(self.folder, "rc6", "0.7.0")
        self.assertEqual(ctx.exception.code, "not_compatible")


if __name__ == "__main__":
    unittest.main()


class CliTests(unittest.TestCase):
    """The three release commands of ``python -m pocket_hub``, on made-up folders."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def run_cli(self, *argv: str) -> tuple[int, str]:
        import contextlib
        import io

        from pocket_hub.cli import main

        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = main(list(argv))
        return code, out.getvalue()

    def test_verify_release(self) -> None:
        folder = write_release(self.root / "rc6", release_files())
        code, text = self.run_cli("verify-release", str(folder))
        self.assertEqual(code, 0, text)
        self.assertIn("compatible with the X4 Pro", text)
        (folder / "firmware.bin").write_bytes(b"\xe9" + bytes(10))
        code, text = self.run_cli("verify-release", str(folder))
        self.assertEqual(code, 1)
        self.assertIn("not verified", text)

    def test_release_manifest_then_import(self) -> None:
        folder = self.root / "out"
        folder.mkdir()
        (folder / "firmware.bin").write_bytes(fake_image())
        (folder / "build-info.json").write_text(
            json.dumps(
                {"pocket_brain_commit": "1" * 40, "pocket_brain_dirty": False, "crosspoint_commit": "2" * 40}
            )
        )
        code, text = self.run_cli(
            "release-manifest", str(folder), "--tag", "rc6", "--version", "0.7.0", "--upgrade-from", "rc5"
        )
        self.assertEqual(code, 0, text)
        sums = "".join(
            f"{sha((folder / n).read_bytes())}  {n}\n" for n in sorted(p.name for p in folder.iterdir())
        )
        (folder / "SHA256SUMS").write_text(sums)
        code, text = self.run_cli("import-release", str(folder), "--data-dir", str(self.root / "data"))
        self.assertEqual(code, 0, text)
        self.assertTrue((self.root / "data" / "firmware" / "rc6" / "firmware.bin").is_file())


class ProvenanceTests(unittest.TestCase):
    """The optional ``provenance`` object (Loop 021): how to rebuild the same bytes."""

    PROV: ClassVar[dict[str, object]] = {
        "freeink_sdk_commit": "3" * 40,
        "source_date_epoch": 1765000000,
        "platformio_core": "6.2.0",
        "built_by": "release.sh",
    }

    def parse(self, **override: Any) -> firmware.Manifest:
        image = fake_image()
        return firmware.parse_manifest(json.dumps(manifest_for(image, **override)).encode())

    def test_absent_is_fine_and_stays_absent(self) -> None:
        m = self.parse()
        self.assertEqual(m.provenance, ())
        self.assertNotIn("provenance", m.to_json())

    def test_present_is_read_and_written_back(self) -> None:
        m = self.parse(provenance=self.PROV)
        self.assertEqual(dict(m.provenance), self.PROV)
        self.assertEqual(firmware.parse_manifest(json.dumps(m.to_json()).encode()), m)

    def test_every_field_is_checked(self) -> None:
        bad = (
            {**self.PROV, "freeink_sdk_commit": "nope"},
            {**self.PROV, "source_date_epoch": "yesterday"},
            {**self.PROV, "platformio_core": "latest"},
            {**self.PROV, "built_by": "someone"},
            {**self.PROV, "extra": "x"},
            {k: v for k, v in self.PROV.items() if k != "built_by"},
            "release.sh",
        )
        for value in bad:
            with self.subTest(value=value), self.assertRaises(BadRelease) as ctx:
                self.parse(provenance=value)
            self.assertEqual(ctx.exception.code, "bad_manifest")

    def test_release_sh_build_info_fills_it(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "firmware.bin").write_bytes(fake_image())
            info = {
                "pocket_brain_commit": "1" * 40,
                "pocket_brain_dirty": False,
                "crosspoint_commit": "2" * 40,
                "freeink_sdk_commit": "3" * 40,
                "source_date_epoch": 1765000000,
                "platformio_core": "6.2.0",
            }
            (folder / "build-info.json").write_text(json.dumps(info))
            m = firmware.build_manifest(folder, "rc6", "0.7.0", ("rc5",), built_by="release-draft")
            self.assertEqual(dict(m.provenance), {**self.PROV, "built_by": "release-draft"})
            firmware.write_manifest(folder, m)
            names = sorted(p.name for p in folder.iterdir())
            sums = "".join(f"{sha((folder / n).read_bytes())}  {n}\n" for n in names)
            (folder / "SHA256SUMS").write_text(sums)
            shown = verify_folder(folder).to_json()
            self.assertEqual(shown["provenance"]["built_by"], "release-draft")
            self.assertEqual(shown["pocket_brain_commit"], "1" * 40)
