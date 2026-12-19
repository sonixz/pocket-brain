"""« My device » (Loops 024, 025): the real reader from the page, tested with fakes only.

The port list is made up (no registry is read) and the runner is the simulated esptool, with two
more ways to fail (no esptool, a port that does not answer). No program is started, no port is
opened, nothing is written to a reader.
"""

from __future__ import annotations

import json
import tempfile
import time
import unittest
from collections.abc import Sequence
from pathlib import Path
from typing import Any

from pocket_hub.backup_flow import SimulatedEsptool
from pocket_hub.esptool_exec import RunResult
from pocket_hub.mydevice import (
    BUILT,
    CHECK_IDS,
    IDENTIFY_FRESH_S,
    JOURNAL_FILE,
    NEEDED_BYTES,
    WRITES,
    MyDevice,
)
from pocket_hub.operations import FLASH_SIZE, Journal, Refused

X4 = {"port": "COM7", "vid": "303A", "pid": "1001", "identification": "possible_x4pro"}
BT = {"port": "COM4", "vid": "", "pid": "", "identification": "bluetooth"}
NOW = 1_800_000_000.0


class FakePorts:
    """Windows's read-only list, made up. Change ``ports`` to plug or unplug."""

    def __init__(self, ports: list[dict[str, str]] | None = None, state: str = "read-only") -> None:
        self.ports = [X4, BT] if ports is None else ports
        self._state = state

    @property
    def state(self) -> str:
        return self._state

    def listing(self) -> dict[str, Any]:
        return {"state": self._state, "ports": [dict(p) for p in self.ports], "listed_at": 1}


class FakeRunner:
    """SimulatedEsptool plus two failures it does not have, and a record of every argument list."""

    def __init__(self, outcome: str = "works", calls: list[list[str]] | None = None, reader: int = 1) -> None:
        self.outcome = outcome
        self.calls = calls if calls is not None else []
        self.sim = SimulatedEsptool("works" if outcome in {"no_esptool", "port_silent"} else outcome)
        self.sim.reader = reader

    def run(self, argv: Sequence[str], timeout_s: float) -> RunResult:
        self.calls.append(list(argv))
        if self.outcome == "no_esptool":
            return RunResult(127, "esptool not found")
        if self.outcome == "port_silent" and "flash-id" in argv:
            return RunResult(2, "Could not open COM7, the port is busy or doesn't exist.")
        return self.sim.run(argv, timeout_s)


class Clock:
    def __init__(self) -> None:
        self.now = NOW

    def __call__(self) -> float:
        return self.now


def wait(md: MyDevice, job_id: str) -> dict[str, Any]:
    for _ in range(400):
        job = md.job_json(job_id)
        if job["state"] != "running":
            return job
        time.sleep(0.01)
    raise AssertionError("the job did not finish")


class Base(unittest.TestCase):
    outcome = "works"

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.ports = FakePorts()
        self.clock = Clock()
        self.calls: list[list[str]] = []
        self.reader = 1  # which made-up reader answers on the port
        self.md = MyDevice(
            self.ports,
            self.data,
            lambda: FakeRunner(self.outcome, self.calls, self.reader),
            ("esptool",),
            clock=self.clock,
            free_bytes=lambda _p: 10 * NEEDED_BYTES,
        )

    def failed(self, answer: dict[str, Any]) -> list[str]:
        return [c["id"] for c in answer["checks"] if not c["ok"]]

    def run_kind(self, kind: str) -> dict[str, Any]:
        ready = self.md.prepare(kind)
        self.assertTrue(ready["ready"], ready)
        return wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)

    def identify(self) -> dict[str, Any]:
        self.md.choose("COM7")
        return self.run_kind("identify")


class PortTests(Base):
    def test_nothing_is_chosen_for_the_owner(self) -> None:
        view = self.md.view()
        self.assertEqual(view["state"], "on")
        self.assertIsNone(view["chosen"])
        self.assertEqual(
            [(p["port"], p["choosable"]) for p in view["ports"]], [("COM7", True), ("COM4", False)]
        )
        answer = self.md.prepare("identify")
        self.assertEqual(self.failed(answer), ["port_chosen", "port_listed"])
        self.assertNotIn("plan", answer)

    def test_a_port_must_be_in_the_list_and_well_formed(self) -> None:
        for bad in ("COM0", "COM7; del", "/dev/ttyACM0", "\\\\.\\COM7", "COM12"):
            with self.subTest(port=bad), self.assertRaises(Refused):
                self.md.choose(bad)
        self.assertEqual(self.md.choose("com7")["chosen"], "COM7")

    def test_a_port_that_is_not_possibly_an_x4pro_can_be_chosen_but_not_used(self) -> None:
        self.md.choose("COM4")
        self.assertEqual(self.failed(self.md.prepare("identify")), ["port_listed"])
        self.assertEqual(self.calls, [["esptool", "version"]])  # nothing but version ran

    def test_off_without_a_runner_or_without_the_port_list(self) -> None:
        off = MyDevice(self.ports, self.data, None)
        self.assertEqual((off.state, off.view()["ports"], off.view()["records"]), ("off", [], []))
        with self.assertRaises(Refused) as err:
            off.prepare("identify")
        self.assertEqual(err.exception.code, "hardware_off")
        linux = MyDevice(FakePorts(state="unsupported"), self.data, lambda: FakeRunner())
        self.assertEqual(linux.state, "no_port_list")
        with self.assertRaises(Refused):
            linux.choose("COM7")


class IdentifyTests(Base):
    def test_identify_runs_flash_id_only_after_the_phrase(self) -> None:
        self.md.choose("COM7")
        ready = self.md.prepare("identify")
        self.assertEqual([c["id"] for c in ready["checks"]], list(CHECK_IDS["identify"]))
        self.assertTrue(ready["plan"]["phrase"].startswith("identify usb-com7 "))
        self.assertEqual(self.calls, [["esptool", "version"]])
        with self.assertRaises(Refused) as err:
            self.md.start(ready["plan"]["id"], "identify usb-com7 0000")
        self.assertEqual(err.exception.code, "wrong_phrase")
        self.assertEqual(self.calls, [["esptool", "version"]])
        job = wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual((job["state"], job["result"]["code"], job["real"]), ("done", "identified", True))
        self.assertEqual(job["stages"], [{"id": "flash_id", "state": "done"}])
        flash_id = self.calls[-1]
        self.assertEqual(flash_id[flash_id.index("--port") + 1], "COM7")
        self.assertIn("flash-id", flash_id)
        self.assertEqual(self.md.view()["identified_at"], int(NOW))

    def test_a_plan_runs_once(self) -> None:
        self.md.choose("COM7")
        ready = self.md.prepare("identify")
        wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        with self.assertRaises(Refused) as err:
            self.md.start(ready["plan"]["id"], ready["plan"]["phrase"])
        self.assertEqual(err.exception.code, "unknown_plan")

    def test_an_expired_plan_is_refused(self) -> None:
        self.md.choose("COM7")
        ready = self.md.prepare("identify")
        self.clock.now += 3600
        with self.assertRaises(Refused) as err:
            self.md.start(ready["plan"]["id"], ready["plan"]["phrase"])
        self.assertEqual(err.exception.code, "plan_expired")

    def test_a_reader_unplugged_after_the_plan_stops_before_esptool(self) -> None:
        self.md.choose("COM7")
        ready = self.md.prepare("identify")
        self.ports.ports = [BT]
        job = wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "no_device"))
        self.assertNotIn("flash-id", [a for call in self.calls for a in call])


class IdentifyFailureTests(Base):
    def test_no_esptool(self) -> None:
        self.outcome = "no_esptool"
        self.md.choose("COM7")
        self.assertEqual(self.failed(self.md.prepare("identify")), ["esptool"])

    def test_a_port_that_does_not_answer(self) -> None:
        self.outcome = "port_silent"
        job = self.identify()
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "esptool_failed"))
        self.assertEqual(job["stages"], [{"id": "flash_id", "state": "failed"}])
        self.assertIsNone(self.md.view()["identified_at"])

    def test_another_flash_chip(self) -> None:
        self.outcome = "wrong_flash"
        self.assertEqual(self.identify()["result"]["code"], "wrong_flash")


class BackupTests(Base):
    def test_a_backup_needs_a_fresh_identify_of_the_same_port(self) -> None:
        self.md.choose("COM7")
        answer = self.md.prepare("backup")
        self.assertEqual([c["id"] for c in answer["checks"]], list(CHECK_IDS["backup"]))
        self.assertEqual(self.failed(answer), ["identified"])
        self.run_kind("identify")
        self.assertEqual(self.failed(self.md.prepare("backup")), [])
        self.clock.now += IDENTIFY_FRESH_S + 60
        self.assertEqual(self.failed(self.md.prepare("backup")), ["identified"])

    def test_a_backup_reads_twice_keeps_one_read_only_file_and_its_record(self) -> None:
        self.identify()
        job = self.run_kind("backup")
        self.assertEqual((job["state"], job["result"]["code"]), ("done", "backed_up"), job)
        self.assertEqual([s["state"] for s in job["stages"]], ["done"] * 4)
        reads = [c for c in self.calls if "read-flash" in c]
        self.assertEqual(len(reads), 2)
        self.assertNotEqual(reads[0][-1], reads[1][-1])
        record = job["result"]["record"]
        self.assertEqual(
            (record["bytes"], record["ok"], record["read_only"], record["real"]),
            (FLASH_SIZE, True, True, True),
        )
        self.assertIn("real backups folder", job["result"]["folder"])
        kept = sorted(p.name for p in (self.data / "backups").iterdir())
        self.assertEqual(kept, [record["file"], record["file"].replace(".bin", ".json")])
        self.assertFalse((self.data / "simulated").exists())
        text = json.dumps(job)
        self.assertNotIn(str(self.data), text)  # never a full path

    def test_an_unplugged_reader_leaves_no_file(self) -> None:
        self.identify()
        self.outcome = "unplugged"
        job = self.run_kind("backup")
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "read_failed"))
        self.assertEqual(list((self.data / "backups").glob("*.bin")), [])
        self.assertNotIn("record", job["result"])

    def test_two_reads_that_differ_are_both_kept_read_only(self) -> None:
        self.identify()
        self.outcome = "reads_differ"
        job = self.run_kind("backup")
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "reads_differ"))
        bins = list((self.data / "backups").glob("*.bin"))
        self.assertEqual(len(bins), 2)
        self.assertTrue(all(not p.stat().st_mode & 0o222 for p in bins))

    def test_a_backup_that_fails_its_checks_is_kept_and_says_so(self) -> None:
        self.identify()
        self.outcome = "boots_app1"
        job = self.run_kind("backup")
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "backup_check_failed"))
        self.assertFalse(job["result"]["record"]["ok"])
        self.assertEqual(job["stages"][-1], {"id": "checks", "state": "failed"})

    def test_not_enough_room_or_a_folder_that_cannot_be_written(self) -> None:
        self.identify()
        self.md.free_bytes = lambda _p: NEEDED_BYTES - 1
        self.assertEqual(self.failed(self.md.prepare("backup")), ["free_space"])
        self.md.free_bytes = lambda _p: 10 * NEEDED_BYTES
        (self.data / "backups").rmdir() if (self.data / "backups").exists() else None
        (self.data / "backups").write_text("not a folder")
        self.assertEqual(self.failed(self.md.prepare("backup")), ["folder_ready"])


class SafetyTests(Base):
    def test_only_four_actions_exist_and_writes_start_locked(self) -> None:
        self.md.choose("COM7")
        self.assertEqual(BUILT, ("identify", "backup", "flash_app", "restore"))
        for kind in ("erase", "efuse", "write", "unlock"):
            with self.subTest(kind=kind), self.assertRaises(Refused) as err:
                self.md.prepare(kind)
            self.assertEqual(err.exception.code, "unknown_operation")
        self.assertFalse(self.md.writes_open)
        for kind in WRITES:
            self.assertIn("writes_open", self.failed(self.md.prepare(kind, "rc6", "x")))
        self.assertEqual([c for c in self.calls if "write-flash" in c], [])

    def test_one_real_job_at_a_time(self) -> None:
        self.md.choose("COM7")
        slow = SimulatedEsptool("works", read_s=0.3)
        self.md.runner_factory = lambda: slow
        self.run_kind("identify")
        ready = self.md.prepare("backup")
        job = self.md.start(ready["plan"]["id"], ready["plan"]["phrase"])
        self.assertIn("no_job", self.failed(self.md.prepare("identify")))
        with self.assertRaises(Refused) as err:
            self.md.choose("COM4")
        self.assertEqual(err.exception.code, "job_running")
        self.assertEqual(wait(self.md, job.id)["result"]["code"], "backed_up")

    def test_every_event_goes_to_the_journal_file_marked_real(self) -> None:
        self.identify()
        self.run_kind("backup")
        lines = [json.loads(x) for x in (self.data / JOURNAL_FILE).read_text().splitlines()]
        events = [e["event"] for e in lines]
        self.assertEqual(events[0], "chosen")
        self.assertEqual(events.count("executed"), 2)
        self.assertTrue(all(e["real"] for e in lines))
        self.assertTrue(Journal.verify([{k: v for k, v in e.items() if k != "real"} for e in lines]))
        self.assertTrue(self.md.view()["chain_ok"])
        self.assertNotIn("Manufacturer", (self.data / JOURNAL_FILE).read_text())  # esptool output dropped

    def test_the_view_never_holds_a_path_or_esptool_output(self) -> None:
        self.identify()
        self.run_kind("backup")
        text = json.dumps(self.md.view())
        self.assertNotIn(str(self.data), text)
        self.assertNotIn("Detected flash size", text)


if __name__ == "__main__":
    unittest.main()


class FakeCatalogue:
    """One verified release, rc6, as releases.Catalogue lists it: a small made-up image."""

    def __init__(self, folder: Path) -> None:
        self.folder = folder
        image = folder / "rc6" / "firmware.bin"
        image.parent.mkdir(parents=True)
        image.write_bytes(b"\xe9" + bytes(4095))
        import hashlib

        self.sha = hashlib.sha256(image.read_bytes()).hexdigest()
        self.releases = [
            {
                "tag": "rc6",
                "version": "0.7.0",
                "compatible": True,
                "image_sha256": self.sha,
                "image_bytes": 4096,
            }
        ]

    def local(self) -> list[dict[str, Any]]:
        return [dict(r) for r in self.releases]

    def find_image(self, sha256: str) -> dict[str, Any] | None:
        return next((dict(r) for r in self.releases if r["image_sha256"] == sha256 and r["compatible"]), None)


class WriteTests(Base):
    """Loop 025 (D-072, D-073): install and restore, behind the lock, against the simulated esptool."""

    def setUp(self) -> None:
        super().setUp()
        self.catalogue = FakeCatalogue(self.data / "releases")
        self.md.catalogue = self.catalogue

    def ready_reader(self) -> str:
        """Identify, back up, identify again (a backup restarts the reader), open the lock."""
        self.identify()
        backup = self.run_kind("backup")["result"]["record"]["file"]
        self.run_kind("identify")
        self.md.open_writes("write to my reader")
        return str(backup)

    def write(self, kind: str, **target: str) -> dict[str, Any]:
        ready = self.md.prepare(kind, target.get("tag", ""), target.get("backup", ""))
        self.assertTrue(ready["ready"], ready)
        self.assertTrue(ready["write"])
        return wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)

    def writes(self) -> list[list[str]]:
        return [c for c in self.calls if "write-flash" in c or "verify-flash" in c]

    # --- the lock -----------------------------------------------------------------------------

    def test_the_lock_opens_only_with_the_sentence_in_either_language(self) -> None:
        self.md.choose("COM7")
        for wrong in ("", "yes", "write to my reader please", "WRITE"):
            with self.subTest(wrong=wrong), self.assertRaises(Refused) as err:
                self.md.open_writes(wrong)
            self.assertEqual(err.exception.code, "wrong_sentence")
        self.assertFalse(self.md.writes_open)
        self.md.open_writes("  Écrire   sur ma liseuse ")
        self.assertTrue(self.md.view()["writes_open"])
        self.md.close_writes()
        self.assertFalse(self.md.writes_open)
        events = [e["event"] for e in self.md.journal.entries()]
        self.assertIn("writes_opened", events)
        self.assertIn("writes_closed", events)

    def test_a_new_hub_starts_locked(self) -> None:
        self.ready_reader()
        again = MyDevice(self.ports, self.data, lambda: FakeRunner(), ("esptool",), clock=self.clock)
        self.assertFalse(again.writes_open)

    def test_closing_the_lock_after_the_plan_stops_before_esptool(self) -> None:
        self.ready_reader()
        ready = self.md.prepare("flash_app", "rc6")
        self.md.close_writes()
        job = wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "writes_locked")
        self.assertEqual(self.writes(), [])

    # --- install ------------------------------------------------------------------------------

    def test_an_install_writes_at_0x10000_then_verifies(self) -> None:
        self.ready_reader()
        job = self.write("flash_app", tag="rc6")
        self.assertEqual(job["result"]["code"], "flashed")
        self.assertEqual(
            [c for c in job["stages"]], [{"id": s, "state": "done"} for s in ("flash_id", "write", "verify")]
        )
        write, verify = self.writes()
        self.assertEqual(
            write[write.index("write-flash") :][-2:],
            ["0x10000", str(self.data / "releases" / "rc6" / "firmware.bin")],
        )
        self.assertEqual(verify[verify.index("verify-flash") :][-2], "0x10000")

    def test_each_install_guardrail_fails_alone(self) -> None:
        self.ready_reader()
        self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), [])
        with self.subTest("release"):
            self.assertEqual(self.failed(self.md.prepare("flash_app", "rc7")), ["release"])
        with self.subTest("identify too old"):
            self.clock.now += IDENTIFY_FRESH_S + 1
            self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), ["identified"])
            self.clock.now -= IDENTIFY_FRESH_S + 1
        with self.subTest("backup older than 24 hours"):
            self.clock.now += 25 * 3600
            self.run_kind("identify")
            self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), ["backup"])
            self.clock.now -= 25 * 3600
            self.run_kind("identify")
        with self.subTest("another reader on the port"):
            self.reader = 2
            self.run_kind("identify")
            self.assertEqual(set(self.failed(self.md.prepare("flash_app", "rc6"))), {"backup", "same_reader"})
            self.reader = 1
            self.run_kind("identify")
        with self.subTest("esptool missing"):
            self.outcome = "no_esptool"
            self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), ["esptool"])
            self.outcome = "works"
        with self.subTest("lock"):
            self.md.close_writes()
            self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), ["writes_open"])
        self.assertEqual(self.writes(), [])

    def test_a_backup_that_is_no_longer_read_only_is_not_relied_on(self) -> None:
        backup = self.ready_reader()
        (self.data / "backups" / backup).chmod(0o600)
        self.assertEqual(self.failed(self.md.prepare("flash_app", "rc6")), ["backup"])
        self.assertEqual(self.failed(self.md.prepare("restore", "", backup)), ["backup"])

    def test_an_install_that_does_not_verify_says_so(self) -> None:
        self.ready_reader()
        self.outcome = "verify_fails"
        job = self.write("flash_app", tag="rc6")
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "verify_failed"))

    # --- restore ------------------------------------------------------------------------------

    def test_a_restore_writes_this_readers_backup_at_0x0_then_verifies(self) -> None:
        backup = self.ready_reader()
        job = self.write("restore", backup=backup)
        self.assertEqual(job["result"]["code"], "restored")
        write, verify = self.writes()
        self.assertEqual(write[-2:], ["0x0", str(self.data / "backups" / backup)])
        self.assertEqual(verify[-2:], ["0x0", str(self.data / "backups" / backup)])

    def test_a_restore_is_refused_for_another_readers_backup(self) -> None:
        backup = self.ready_reader()
        self.reader = 2
        self.run_kind("identify")
        self.assertEqual(self.failed(self.md.prepare("restore", "", backup)), ["same_reader"])

    def test_the_executor_checks_the_reader_again_at_the_last_moment(self) -> None:
        backup = self.ready_reader()
        ready = self.md.prepare("restore", "", backup)
        self.reader = 2  # another reader plugged in between the plan and the start
        job = wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "other_reader")
        self.assertEqual(self.writes(), [])

    def test_a_restore_is_refused_for_an_old_unchecked_or_unnamed_backup(self) -> None:
        backup = self.ready_reader()
        with self.subTest("old"):
            self.clock.now += 25 * 3600
            self.run_kind("identify")
            self.assertEqual(self.failed(self.md.prepare("restore", "", backup)), ["backup"])
            self.clock.now -= 25 * 3600
            self.run_kind("identify")
        with self.subTest("not one of this Hub's"):
            self.assertEqual(
                set(self.failed(self.md.prepare("restore", "", "x4pro-other-a.bin"))),
                {"backup", "same_reader"},
            )
        with self.subTest("fails its checks"):
            self.outcome = "boots_app1"
            self.clock.now += 1  # a backup's file name is its second: never the same file twice
            failing = self.run_kind("backup")["result"]["record"]["file"]
            self.outcome = "works"
            self.run_kind("identify")
            self.assertIn("backup", self.failed(self.md.prepare("restore", "", failing)))
        with self.subTest("says no reader"):
            record = self.data / "backups" / backup.replace(".bin", ".json")
            record.chmod(0o600)
            data = json.loads(record.read_text())
            del data["reader_ref"]
            record.write_text(json.dumps(data))
            self.assertEqual(self.failed(self.md.prepare("restore", "", backup)), ["same_reader"])
        self.assertEqual(self.writes(), [])

    def test_two_reads_that_differ_leave_nothing_to_restore(self) -> None:
        self.identify()
        self.outcome = "reads_differ"
        self.md.prepare("backup")
        ready = self.md.prepare("backup")
        job = wait(self.md, self.md.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "reads_differ")
        self.assertEqual(self.md.records(), [])  # no record: nothing a restore could name

    # --- what is kept -------------------------------------------------------------------------

    def test_the_reader_is_known_by_a_keyed_hash_never_its_mac(self) -> None:
        from pocket_hub.backup_flow import made_up_mac

        backup = self.ready_reader()
        record = json.loads((self.data / "backups" / backup.replace(".bin", ".json")).read_text())
        self.assertRegex(record["reader_ref"], r"^[0-9a-f]{64}$")
        mac = made_up_mac(1)
        for text in (
            json.dumps(record),
            json.dumps(self.md.view()),
            (self.data / JOURNAL_FILE).read_text(),
        ):
            self.assertNotIn(mac, text)
            self.assertNotIn(record["reader_ref"], json.dumps(self.md.view()))
        view = self.md.view()
        self.assertTrue(view["records"][0]["this_reader"])
        self.assertTrue(view["identified_reader"])
        self.assertEqual(view["releases"][0]["tag"], "rc6")


class HttpTests(unittest.TestCase):
    """The API under /api/mydevice, through the real server, with the fakes above."""

    def setUp(self) -> None:
        import threading

        from pocket_hub.devices import SimulatedSource
        from pocket_hub.operations import OperationsService
        from pocket_hub.server import HubHandler, HubServer

        HubHandler.quiet = True
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        source = SimulatedSource("x4pro")
        self.md = MyDevice(
            FakePorts(),
            self.data,
            lambda: FakeRunner(),
            ("esptool",),
            free_bytes=lambda _p: 10 * NEEDED_BYTES,
        )
        self.server = HubServer(0, source, OperationsService(source=source), None, None, None, self.md)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def call(
        self, method: str, path: str, body: dict[str, Any] | None = None, origin: bool = True
    ) -> tuple[int, dict[str, Any]]:
        import http.client

        from pocket_hub.server import HOST

        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=10)
        headers = {
            "Host": f"{HOST}:{self.server.port}",
            "Cookie": f"pocket_hub={self.server.token}",
            "Content-Type": "application/json",
        }
        if origin:
            headers["Origin"] = f"http://{HOST}:{self.server.port}"
        conn.request(method, path, json.dumps(body) if body is not None else None, headers)
        res = conn.getresponse()
        data = json.loads(res.read() or b"{}")
        conn.close()
        return res.status, data

    def test_status_says_real_actions_are_on_request(self) -> None:
        status = self.call("GET", "/api/status")[1]
        self.assertEqual(
            (status["hardware_actions"], status["my_device"], status["device_source"]),
            ("on_request", "on", "simulated"),
        )
        self.md.runner_factory = None
        status = self.call("GET", "/api/status")[1]
        self.assertEqual((status["hardware_actions"], status["my_device"]), ("disabled", "off"))

    def test_identify_through_the_api(self) -> None:
        self.assertEqual(self.call("POST", "/api/mydevice/choose", {"port": "COM7"})[0], 200)
        status, ready = self.call("POST", "/api/mydevice/prepare", {"kind": "identify"})
        self.assertEqual(status, 200)
        status, started = self.call(
            "POST", "/api/mydevice/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.assertEqual(status, 202)
        self.assertTrue(started["job"]["real"])
        job = wait(self.md, started["job"]["id"])
        self.assertEqual(job["result"]["code"], "identified")
        self.assertEqual(self.call("GET", f"/api/mydevice/jobs/{job['id']}")[1]["job"]["state"], "done")

    def test_a_cross_site_post_or_a_later_operation_is_refused(self) -> None:
        self.assertEqual(self.call("POST", "/api/mydevice/choose", {"port": "COM7"}, origin=False)[0], 403)
        self.assertIsNone(self.md.chosen.port)
        self.call("POST", "/api/mydevice/choose", {"port": "COM7"})
        status, answer = self.call("POST", "/api/mydevice/prepare", {"kind": "restore", "backup": "x"})
        self.assertEqual(status, 200)
        self.assertFalse(answer["ready"])
        self.assertFalse(answer["checks"][0]["ok"])  # writes_open: the lock is closed at launch
        status, answer = self.call("POST", "/api/mydevice/prepare", {"kind": "erase"})
        self.assertEqual((status, answer["error"]), (409, "unknown_operation"))
        status, answer = self.call("POST", "/api/mydevice/prepare", {"kind": 7})
        self.assertEqual(status, 409)

    def test_off_the_api_says_so(self) -> None:
        self.server.mydevice = None
        self.assertEqual(self.call("GET", "/api/mydevice")[1]["state"], "off")
        status, answer = self.call("POST", "/api/mydevice/choose", {"port": "COM7"})
        self.assertEqual((status, answer["error"]), (404, "hardware_off"))
