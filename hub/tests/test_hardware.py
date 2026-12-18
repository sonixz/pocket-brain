"""The real executor and the `hardware` command, against a fake esptool and a made-up 16 MB flash.

Nothing here starts a program or opens a port: the runner is a stand-in that records each argument
list and answers like esptool 5.3.0 would.
"""

from __future__ import annotations

import hashlib
import json
import struct
import tempfile
import unittest
import zlib
from collections.abc import Sequence
from pathlib import Path

from pocket_hub.dump import check_backup
from pocket_hub.esptool_exec import EsptoolExecutor, RunResult, parse_flash_id
from pocket_hub.hardware import run_phase
from pocket_hub.operations import FLASH_SIZE, OperationRequest, build_plan
from pocket_hub.releases import Catalogue
from pocket_hub.usb import UsbLister

from .fakes_firmware import fake_image, release_files, write_release
from .test_usb import X4PRO_PLUGGED

NOW = 1_800_000_000.0
FLASH_ID_OUT = "Chip type: ESP32-S3 (made up)\nManufacturer: 0b\nDevice: 4018\nDetected flash size: 16MB\n"


def made_up_flash(boot: int = 0) -> bytes:
    """16 MB shaped like the X4 Pro's: a partition table, otadata selecting app0 (or app1), an app."""
    data = bytearray(b"\xff" * FLASH_SIZE)
    entries = [
        ("nvs", 1, 2, 0x9000, 0x5000),
        ("otadata", 1, 0, 0xE000, 0x2000),
        ("app0", 0, 0x10, 0x10000, 0x640000),
        ("app1", 0, 0x11, 0x650000, 0x640000),
    ]
    table = b"".join(
        b"\xaa\x50" + struct.pack("<BBII", t, s, o, z) + name.encode().ljust(16, b"\0") + bytes(4)
        for name, t, s, o, z in entries
    )
    table += b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(table).digest()  # noqa: S324 (the format's MD5)
    data[0x8000 : 0x8000 + len(table)] = table
    seq = 1 + boot
    entry = struct.pack("<I", seq) + b"\xff" * 20 + struct.pack("<I", 2)
    entry += struct.pack("<I", zlib.crc32(entry[:4], 0xFFFFFFFF))
    data[0xE000 : 0xE000 + 32] = entry
    image = fake_image()
    data[0x10000 : 0x10000 + len(image)] = image
    return bytes(data)


class FakeEsptool:
    """Answers like esptool 5.3.0. `flash` is what read-flash returns; `second` the second read."""

    def __init__(self, flash: bytes) -> None:
        self.flash = flash
        self.second: bytes | None = None
        self.calls: list[list[str]] = []
        self.flash_id = FLASH_ID_OUT
        self.write_ok = True
        self.missing = False
        self.reads = 0

    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult:
        argv = list(argv)
        self.calls.append(argv)
        if self.missing:
            return RunResult(127, "esptool not found")
        if argv[-1] == "version":
            return RunResult(0, "5.3.0")
        command = argv[9]
        if command == "flash-id":
            return RunResult(0, self.flash_id)
        if command == "read-flash":
            self.reads += 1
            body = self.second if self.reads == 2 and self.second is not None else self.flash
            Path(argv[-1]).write_bytes(body)
            return RunResult(0, "Read 16777216 bytes")
        if command == "write-flash":
            return RunResult(
                0 if self.write_ok else 2, "Hash of data verified." if self.write_ok else "A fatal error"
            )
        if command == "verify-flash":
            return RunResult(0, "Verification successful (digest matched).")
        return RunResult(2, "unknown command")


class Base(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.data = Path(self.tmp.name)
        self.flash = made_up_flash()
        self.esptool = FakeEsptool(self.flash)
        self.images: dict[str, Path] = {}
        self.executor = EsptoolExecutor(
            self.esptool, ["esptool"], "COM5", self.data, lambda sha: self.images.get(sha), lambda: NOW
        )

    def commands(self) -> list[str]:
        return [c[9] for c in self.esptool.calls if c[-1] != "version"]

    def plan(self, kind: str, **fields: object):  # type: ignore[no-untyped-def]
        from pocket_hub.devices import Device

        device = Device(
            "usb-com5", "X4 Pro on COM5 (real)", "ESP32-S3", "16MB", "app", "COM5", "303A", "1001", "not read"
        )
        return build_plan(
            OperationRequest.from_json({"kind": kind, "device_id": device.id, **fields}), device, NOW
        )


class DumpTests(Base):
    def test_a_good_backup_passes(self) -> None:
        path = self.data / "f.bin"
        path.write_bytes(self.flash)
        checked = check_backup(path, 4096)
        self.assertTrue(checked["ok"], checked)
        self.assertEqual([c["id"] for c in checked["checks"]][-1], "new_image_fits")

    def test_a_reader_booting_app1_is_refused(self) -> None:
        path = self.data / "f.bin"
        path.write_bytes(made_up_flash(boot=1))
        failed = [c["id"] for c in check_backup(path)["checks"] if not c["ok"]]
        self.assertEqual(failed, ["boots_0x10000"])

    def test_a_short_or_broken_dump_fails(self) -> None:
        path = self.data / "f.bin"
        path.write_bytes(self.flash[:-1])
        self.assertFalse(check_backup(path)["ok"])
        broken = bytearray(self.flash)
        broken[0x8000 + 40] ^= 1
        path.write_bytes(bytes(broken))
        self.assertIn("partition_table", [c["id"] for c in check_backup(path)["checks"] if not c["ok"]])

    def test_an_image_larger_than_app0_does_not_fit(self) -> None:
        path = self.data / "f.bin"
        path.write_bytes(self.flash)
        self.assertFalse(check_backup(path, 0x640001)["ok"])


class ExecutorTests(Base):
    def test_flash_id_output_keeps_three_values_only(self) -> None:
        self.assertEqual(
            parse_flash_id(FLASH_ID_OUT + "MAC: (made up)\n"),
            {"size": "16MB", "manufacturer": "0b", "device": "4018"},
        )

    def test_identify(self) -> None:
        result = self.executor.run(self.plan("identify"))
        self.assertEqual((result.executed, result.code), (True, "identified"))
        (call,) = self.esptool.calls
        self.assertEqual(
            call,
            [
                "esptool",
                "--chip",
                "esp32s3",
                "--port",
                "COM5",
                "--before",
                "default-reset",
                "--after",
                "hard-reset",
                "flash-id",
            ],
        )
        self.assertNotIn("made up", result.message)

    def test_another_flash_stops_at_once(self) -> None:
        self.esptool.flash_id = FLASH_ID_OUT.replace("16MB", "4MB")
        result = self.executor.run(self.plan("backup"))
        self.assertEqual(result.code, "wrong_flash")
        self.assertEqual(self.commands(), ["flash-id"])

    def test_backup_reads_twice_keeps_one_and_records_it(self) -> None:
        result = self.executor.run(self.plan("backup"))
        self.assertEqual(result.code, "backed_up", result.message)
        self.assertEqual(self.commands(), ["flash-id", "read-flash", "read-flash"])
        self.assertEqual([c[8] for c in self.esptool.calls], ["no-reset-stub", "no-reset-stub", "hard-reset"])
        backups = sorted(p.name for p in (self.data / "backups").iterdir())
        self.assertEqual(len(backups), 2, backups)  # one dump and its record
        record = json.loads(next((self.data / "backups").glob("*.json")).read_text())
        self.assertEqual(record["sha256"], hashlib.sha256(self.flash).hexdigest())
        self.assertTrue(record["ok"])

    def test_two_different_reads_stop_and_keep_both(self) -> None:
        other = bytearray(self.flash)
        other[-1] ^= 1
        self.esptool.second = bytes(other)
        result = self.executor.run(self.plan("backup"))
        self.assertEqual(result.code, "reads_differ")
        self.assertEqual(len(list((self.data / "backups").glob("*.bin"))), 2)
        self.assertEqual(list((self.data / "backups").glob("*.json")), [])

    def test_a_backup_of_a_reader_booting_app1_is_kept_but_blocks_writes(self) -> None:
        self.esptool.flash = made_up_flash(boot=1)
        result = self.executor.run(self.plan("backup"))
        self.assertEqual(result.code, "backup_check_failed")

    def take_backup_and_image(self) -> tuple[str, int, str, int]:
        self.executor.run(self.plan("backup"))
        backup_sha = hashlib.sha256(self.flash).hexdigest()
        image = fake_image(version="rc6")
        path = self.data / "firmware.bin"
        path.write_bytes(image)
        sha = hashlib.sha256(image).hexdigest()
        self.images[sha] = path
        self.esptool.calls.clear()
        return sha, len(image), backup_sha, int(NOW) - 60

    def flash_plan(self, sha: str, size: int, backup: str, at: int):  # type: ignore[no-untyped-def]
        return self.plan(
            "flash_app", image_sha256=sha, image_size=size, backup_sha256=backup, backup_taken_at=at
        )

    def test_flash_writes_only_at_0x10000_and_verifies(self) -> None:
        sha, size, backup, at = self.take_backup_and_image()
        result = self.executor.run(self.flash_plan(sha, size, backup, at))
        self.assertEqual(result.code, "flashed", result.message)
        self.assertEqual(self.commands(), ["flash-id", "write-flash", "verify-flash"])
        write = self.esptool.calls[1]
        self.assertEqual(
            write[10:17], ["--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep", "0x10000"]
        )
        self.assertEqual(write[-1], str(self.images[sha]))
        self.assertEqual(self.esptool.calls[2][8], "hard-reset")
        for call in self.esptool.calls:
            self.assertFalse([a for a in call if "erase" in a or "efuse" in a])

    def test_a_changed_image_is_never_written(self) -> None:
        sha, size, backup, at = self.take_backup_and_image()
        self.images[sha].write_bytes(fake_image(version="other"))
        result = self.executor.run(self.flash_plan(sha, size, backup, at))
        self.assertEqual((result.code, result.executed), ("image_changed", False))
        self.assertEqual(self.esptool.calls, [])

    def test_a_backup_the_hub_did_not_take_is_refused(self) -> None:
        sha, size, _, at = self.take_backup_and_image()
        result = self.executor.run(self.flash_plan(sha, size, "c" * 64, at))
        self.assertEqual((result.code, result.executed), ("backup_unknown", False))

    def test_a_failed_write_stops_before_verify(self) -> None:
        sha, size, backup, at = self.take_backup_and_image()
        self.esptool.write_ok = False
        result = self.executor.run(self.flash_plan(sha, size, backup, at))
        self.assertEqual(result.code, "write_failed")
        self.assertEqual(self.commands(), ["flash-id", "write-flash"])

    def test_restore_is_not_built(self) -> None:
        plan = self.plan(
            "restore",
            image_sha256="a" * 64,
            image_size=FLASH_SIZE,
            backup_sha256="b" * 64,
            backup_taken_at=int(NOW) - 60,
        )
        result = self.executor.run(plan)
        self.assertEqual((result.code, result.executed), ("restore_not_built", False))
        self.assertEqual(self.esptool.calls, [])


class HardwareCommandTests(Base):
    def run_cli(
        self, phase: str, typed: str, tag: str = "", port: str = "COM5", usb: UsbLister | None = None
    ) -> tuple[int, str]:
        said: list[str] = []
        code = run_phase(
            phase,
            tag,
            port,
            self.data,
            usb or UsbLister(X4PRO_PLUGGED),
            self.esptool,
            ["esptool"],
            ask=lambda _: typed,
            say=said.append,
            clock=lambda: NOW,
        )
        return code, "\n".join(said)

    def test_a_port_not_listed_as_an_x4pro_is_never_opened(self) -> None:
        code, text = self.run_cli("identify", "", port="COM9")
        self.assertEqual(code, 2)
        self.assertIn("Nothing was opened", text)
        self.assertEqual(self.esptool.calls, [])

    def test_no_esptool_no_plan(self) -> None:
        self.esptool.missing = True
        code, text = self.run_cli("identify", "")
        self.assertEqual(code, 2)
        self.assertIn("pip install esptool==5.3.0", text)

    def test_a_wrong_phrase_runs_nothing_and_is_journaled(self) -> None:
        code, text = self.run_cli("identify", "yes")
        self.assertEqual(code, 1)
        self.assertIn("wrong_phrase", text)
        self.assertEqual(self.commands(), [])
        events = [
            json.loads(line)["event"] for line in (self.data / "journal.jsonl").read_text().splitlines()
        ]
        self.assertEqual(events, ["planned", "refused"])

    def test_identify_with_the_phrase(self) -> None:
        said: list[str] = []
        asked: list[str] = []

        def ask(prompt: str) -> str:
            asked.append(prompt)
            return next(x.strip() for x in said if x.startswith("  identify "))

        code = run_phase(
            "identify",
            "",
            "COM5",
            self.data,
            UsbLister(X4PRO_PLUGGED),
            self.esptool,
            ["esptool"],
            ask=ask,
            say=said.append,
            clock=lambda: NOW,
        )
        self.assertEqual(code, 0, "\n".join(said))
        self.assertEqual(self.commands(), ["flash-id"])
        events = [
            json.loads(line)["event"] for line in (self.data / "journal.jsonl").read_text().splitlines()
        ]
        self.assertEqual(events, ["planned", "confirmed", "executed"])

    def test_flash_needs_a_verified_release_and_a_fresh_backup(self) -> None:
        code, text = self.run_cli("flash", "", tag="rc6")
        self.assertEqual(code, 2)
        self.assertIn("no verified release", text)
        Catalogue(None, self.data).import_folder(
            write_release(self.data / "build" / "rc6", release_files(tag="rc6"))
        )
        code, text = self.run_cli("flash", "", tag="rc6")
        self.assertEqual(code, 2)
        self.assertIn("run the backup phase first", text)
        self.assertEqual(self.commands(), [])


if __name__ == "__main__":
    unittest.main()
