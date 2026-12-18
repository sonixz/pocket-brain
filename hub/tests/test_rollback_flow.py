"""The rollback rehearsal (Loop 023): a kept backup written back over the whole flash, in simulation.

Nothing here starts a program, opens a port or writes to a reader. The Hub's real executor still
refuses a restore (test_hardware.py); this rehearsal only ever drives ``SimulatedEsptool``.

The last class runs the whole path with a real release folder when ``POCKET_HUB_RELEASE_DIR`` names
one (for example the RC6 folder CI builds); it is skipped otherwise.
"""

from __future__ import annotations

import os
import tempfile
import unittest
from pathlib import Path
from typing import Any

from pocket_hub.backup_flow import (
    NEEDED_BYTES,
    ROLLBACK_CHECK_IDS,
    ROLLBACK_OUTCOMES,
    BackupFlow,
    SimulatedEsptool,
)
from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import BACKUP_MAX_AGE_S, FLASH_SIZE, Journal, Refused
from pocket_hub.releases import Catalogue

from .test_backup_flow import wait
from .test_update_flow import Clock, UpdateBase


class RollbackBase(UpdateBase):
    def rollback(self, backup: str, outcome: str = "works") -> dict[str, Any]:
        ready = self.flow.prepare_rollback("sim-x4pro-1", backup, outcome)
        self.assertTrue(ready["ready"], ready)
        job = self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"])
        self.assertEqual(job.kind, "restore")
        return wait(self.flow, job.id)

    def stages(self, job: dict[str, Any]) -> list[str]:
        return [s["state"] for s in job["stages"]]


class RollbackPrecheckTests(RollbackBase):
    def test_without_a_backup_there_is_no_plan(self) -> None:
        answer = self.flow.prepare_rollback("sim-x4pro-1", "", "works")
        self.assertEqual([c["id"] for c in answer["checks"]], list(ROLLBACK_CHECK_IDS))
        self.assertEqual(self.failed(answer), ["backup_kept", "backup_passes", "backup_fresh"])
        self.assertNotIn("plan", answer)
        self.assertEqual(self.journal.entries()[-1]["code"], "rollback_prechecks")

    def test_the_plan_writes_the_whole_backup_from_0x0(self) -> None:
        name = self.backup()
        answer = self.flow.prepare_rollback("sim-x4pro-1", name, "works")
        self.assertEqual(self.failed(answer), [])
        plan = answer["plan"]
        record = self.flow.records()[0]
        self.assertTrue(plan["phrase"].startswith("restore sim-x4pro-1 "))
        self.assertEqual(plan["request"]["kind"], "restore")
        self.assertEqual(plan["request"]["image_size"], FLASH_SIZE)
        self.assertEqual(plan["request"]["image_sha256"], record["sha256"])
        self.assertEqual(plan["request"]["backup_sha256"], record["sha256"])
        self.assertTrue(any("from 0x0" in step for step in plan["steps"]))

    def test_an_old_a_writable_or_a_failing_backup_is_refused(self) -> None:
        name = self.backup()
        self.clock.now += BACKUP_MAX_AGE_S + 60
        self.assertEqual(
            self.failed(self.flow.prepare_rollback("sim-x4pro-1", name, "works")), ["backup_fresh"]
        )
        self.clock.now -= BACKUP_MAX_AGE_S + 60
        (self.data / "simulated" / "backups" / name).chmod(0o600)
        self.assertEqual(
            self.failed(self.flow.prepare_rollback("sim-x4pro-1", name, "works")),
            ["backup_kept", "backup_passes"],
        )
        ready = self.flow.prepare("sim-x4pro-1", "boots_app1")
        job = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        bad = job["result"]["record"]["file"]
        self.assertEqual(
            self.failed(self.flow.prepare_rollback("sim-x4pro-1", bad, "works")), ["backup_passes"]
        )

    def test_no_reader_or_another_reader_gives_no_plan(self) -> None:
        name = self.backup()
        self.assertIn("device", self.failed(self.flow.prepare_rollback("sim-nothing", name, "works")))

    def test_a_path_is_never_a_backup_name_and_outcomes_are_fixed(self) -> None:
        name = self.backup()
        outside = str(self.data / "simulated" / "backups" / name)
        self.assertIn("backup_kept", self.failed(self.flow.prepare_rollback("sim-x4pro-1", outside, "works")))
        with self.assertRaises(Refused):
            self.flow.prepare_rollback("sim-x4pro-1", name, "erase")
        self.assertEqual(ROLLBACK_OUTCOMES, ("works", "unplugged", "verify_fails", "wrong_flash"))


class RollbackJobTests(RollbackBase):
    def test_a_rehearsed_rollback_runs_every_stage_and_says_nothing_was_written(self) -> None:
        name = self.backup()
        kept = (self.data / "simulated" / "backups" / name).read_bytes()
        job = self.rollback(name)
        self.assertEqual((job["state"], job["result"]["code"]), ("done", "restored"), job)
        self.assertEqual(self.stages(job), ["done"] * 4)
        self.assertIn("nothing was written", job["result"]["message"])
        self.assertIn("§4b", job["result"]["message"])
        self.assertEqual(job["result"]["would_run"], ["flash-id", "write-flash 0x0", "verify-flash 0x0"])
        self.assertEqual((self.data / "simulated" / "backups" / name).read_bytes(), kept)

    def test_after_a_failed_install_the_same_backup_rolls_back(self) -> None:
        name = self.backup()
        failed = self.install(name, "verify_fails")
        self.assertEqual(failed["result"]["code"], "verify_failed")
        self.assertEqual(self.rollback(name)["result"]["code"], "restored")

    def test_each_failure_stops_at_its_stage(self) -> None:
        name = self.backup()
        for outcome, code, stages in (
            ("unplugged", "write_failed", ["done", "done", "failed", "waiting"]),
            ("verify_fails", "verify_failed", ["done", "done", "done", "failed"]),
            ("wrong_flash", "wrong_flash", ["done", "failed", "waiting", "waiting"]),
        ):
            with self.subTest(outcome=outcome):
                job = self.rollback(name, outcome)
                self.assertEqual((job["state"], job["result"]["code"]), ("failed", code))
                self.assertEqual(self.stages(job), stages)

    def test_a_backup_changed_after_the_plan_stops_at_the_recheck(self) -> None:
        name = self.backup()
        ready = self.flow.prepare_rollback("sim-x4pro-1", name, "works")
        path = self.data / "simulated" / "backups" / name
        path.chmod(0o600)
        path.write_bytes(b"\xff" * FLASH_SIZE)
        job = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "backup_check_failed")
        self.assertEqual(self.stages(job), ["failed", "waiting", "waiting", "waiting"])
        self.assertEqual(job["result"]["would_run"], [])

    def test_the_phrase_is_needed(self) -> None:
        name = self.backup()
        ready = self.flow.prepare_rollback("sim-x4pro-1", name, "works")
        with self.assertRaises(Refused):
            self.flow.start(ready["plan"]["id"], "restore sim-x4pro-1 0000")

    def test_the_simulated_esptool_writes_nothing(self) -> None:
        name = self.backup()
        path = self.data / "simulated" / "backups" / name
        before = {p: p.stat().st_mtime_ns for p in self.data.rglob("*") if p.is_file()}
        answer = SimulatedEsptool().run(["esptool", "write-flash", "0x0", str(path)], 1)
        self.assertIn("at 0x00000000", answer.output)
        self.assertEqual(before, {p: p.stat().st_mtime_ns for p in self.data.rglob("*") if p.is_file()})


@unittest.skipUnless(
    os.environ.get("POCKET_HUB_RELEASE_DIR"), "POCKET_HUB_RELEASE_DIR names no release folder"
)
class RealReleaseFolderTests(unittest.TestCase):
    """A real release folder (RC6 from CI): import, back up, install, roll back. All simulated."""

    def test_backup_install_and_rollback_with_a_real_release(self) -> None:
        folder = Path(os.environ["POCKET_HUB_RELEASE_DIR"])
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            catalogue = Catalogue(None, data)
            imported = catalogue.import_folder(folder)
            tag = str(imported["tag"])
            clock = Clock()
            flow = BackupFlow(
                SimulatedSource("x4pro"),
                data,
                Journal(),
                clock=clock,
                read_s=0.0,
                free_bytes=lambda _p: 10 * NEEDED_BYTES,
                catalogue=catalogue,
            )
            image = data / "firmware" / tag / "firmware.bin"
            digest_before = image.read_bytes()
            refused = flow.prepare_update("sim-x4pro-1", tag, "", "works")
            self.assertIn("backup_kept", [c["id"] for c in refused["checks"] if not c["ok"]])
            ready = flow.prepare("sim-x4pro-1", "works")
            backup = wait(flow, flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
            name = backup["result"]["record"]["file"]
            ready = flow.prepare_update("sim-x4pro-1", tag, name, "works")
            self.assertTrue(ready["ready"], ready)
            self.assertEqual((ready["from"], ready["to"]), ("rc5", tag))
            self.assertEqual(ready["plan"]["request"]["image_sha256"], imported["image_sha256"])
            done = wait(flow, flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
            self.assertEqual(done["result"]["code"], "flashed", done)
            ready = flow.prepare_rollback("sim-x4pro-1", name, "works")
            rolled = wait(flow, flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
            self.assertEqual(rolled["result"]["code"], "restored", rolled)
            self.assertEqual(image.read_bytes(), digest_before)
            self.assertFalse((data / "backups").exists())


if __name__ == "__main__":
    unittest.main()
