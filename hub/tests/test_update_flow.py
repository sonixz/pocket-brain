"""The page's install workflow (Loop 021): a verified release, a kept backup, a simulated esptool.

Nothing here starts a program, opens a port or writes to a reader. The release is made up
(tests/fakes_firmware.py); the backup is taken by the simulated backup workflow first, because an
install is never planned without one.
"""

from __future__ import annotations

import hashlib
import http.client
import json
import tempfile
import threading
import unittest
from pathlib import Path
from typing import Any, ClassVar

from pocket_hub.backup_flow import NEEDED_BYTES, UPDATE_CHECK_IDS, UPDATE_OUTCOMES, BackupFlow
from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import BACKUP_MAX_AGE_S, Journal, OperationsService, Refused
from pocket_hub.releases import Catalogue
from pocket_hub.server import HOST, HubHandler, HubServer

from .fakes_firmware import fake_image, release_files, write_release
from .test_backup_flow import wait

NOW = 1_800_000_000.0


class Clock:
    def __init__(self) -> None:
        self.now = NOW

    def __call__(self) -> float:
        return self.now


class UpdateBase(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.source = SimulatedSource("x4pro")  # one reader running RC5
        self.journal = Journal()
        self.clock = Clock()
        self.catalogue = Catalogue(None, self.data)
        self.image = fake_image(size=8192)
        self.catalogue.import_folder(write_release(self.data / "incoming" / "rc6", release_files(self.image)))
        self.flow = BackupFlow(
            self.source,
            self.data,
            self.journal,
            clock=self.clock,
            read_s=0.0,
            free_bytes=lambda _p: 10 * NEEDED_BYTES,
            catalogue=self.catalogue,
        )

    def backup(self, outcome: str = "works") -> str:
        ready = self.flow.prepare("sim-x4pro-1", outcome)
        job = self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"])
        done = wait(self.flow, job.id)
        self.clock.now += 1  # the next backup gets another file name
        return str(done["result"]["record"]["file"])

    def install(self, backup: str, outcome: str = "works") -> dict[str, Any]:
        ready = self.flow.prepare_update("sim-x4pro-1", "rc6", backup, outcome)
        self.assertTrue(ready["ready"], ready)
        job = self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"])
        self.assertEqual(job.kind, "flash_app")
        return wait(self.flow, job.id)

    def failed(self, answer: dict[str, Any]) -> list[str]:
        return [c["id"] for c in answer["checks"] if not c["ok"]]


class UpdatePrecheckTests(UpdateBase):
    def test_without_a_backup_there_is_no_plan(self) -> None:
        answer = self.flow.prepare_update("sim-x4pro-1", "rc6", "", "works")
        self.assertEqual([c["id"] for c in answer["checks"]], list(UPDATE_CHECK_IDS))
        self.assertEqual(self.failed(answer), ["backup_kept", "backup", "backup_passes"])
        self.assertNotIn("plan", answer)
        self.assertEqual(self.journal.entries()[-1]["code"], "update_prechecks")

    def test_with_a_fresh_kept_backup_the_plan_names_it(self) -> None:
        name = self.backup()
        answer = self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")
        self.assertEqual(self.failed(answer), [])
        self.assertEqual((answer["from"], answer["to"]), ("rc5", "rc6"))
        plan = answer["plan"]
        self.assertTrue(plan["phrase"].startswith("flash sim-x4pro-1 "))
        record = self.flow.records()[0]
        self.assertEqual(plan["request"]["backup_sha256"], record["sha256"])
        self.assertEqual(plan["request"]["image_sha256"], hashlib.sha256(self.image).hexdigest())
        self.assertTrue(any("backup" in step for step in plan["steps"]))

    def test_a_backup_of_a_reader_that_boots_the_other_slot_is_refused(self) -> None:
        name = str(self.flow.records()[0]["file"]) if self.flow.records() else ""
        self.assertEqual(name, "")
        ready = self.flow.prepare("sim-x4pro-1", "boots_app1")
        job = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "backup_check_failed")
        answer = self.flow.prepare_update("sim-x4pro-1", "rc6", job["result"]["record"]["file"], "works")
        self.assertEqual(self.failed(answer), ["backup_passes"])
        self.assertIn(
            "boots_0x10000", next(c for c in answer["checks"] if c["id"] == "backup_passes")["found"]
        )

    def test_an_old_backup_is_refused(self) -> None:
        name = self.backup()
        self.clock.now += BACKUP_MAX_AGE_S + 60
        self.assertEqual(
            self.failed(self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")), ["backup"]
        )

    def test_a_backup_made_writable_is_refused(self) -> None:
        name = self.backup()
        (self.data / "simulated" / "backups" / name).chmod(0o600)
        self.assertEqual(
            self.failed(self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")),
            ["backup_kept", "backup_passes"],
        )

    def test_a_reader_in_download_mode_or_a_missing_release_give_no_plan(self) -> None:
        name = self.backup()
        self.assertIn(
            "release_verified", self.failed(self.flow.prepare_update("sim-x4pro-1", "rc9", name, "works"))
        )
        self.source.set_scenario("download")
        self.assertIn("running", self.failed(self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")))

    def test_a_path_is_never_a_backup_name(self) -> None:
        self.backup()
        outside = str(self.data / "simulated" / "backups" / self.flow.records()[0]["file"])
        self.assertIn(
            "backup_kept", self.failed(self.flow.prepare_update("sim-x4pro-1", "rc6", outside, "works"))
        )

    def test_unknown_outcome_and_no_catalogue_are_refused(self) -> None:
        with self.assertRaises(Refused):
            self.flow.prepare_update("sim-x4pro-1", "rc6", "", "erase")
        self.flow.catalogue = None
        with self.assertRaises(Refused) as caught:
            self.flow.prepare_update("sim-x4pro-1", "rc6", "", "works")
        self.assertEqual(caught.exception.code, "releases_off")


class UpdateJobTests(UpdateBase):
    def test_a_simulated_install_runs_every_stage_and_says_nothing_was_written(self) -> None:
        job = self.install(self.backup())
        self.assertEqual((job["state"], job["result"]["code"]), ("done", "flashed"), job)
        self.assertEqual([s["state"] for s in job["stages"]], ["done"] * 4)
        self.assertEqual(job["kind"], "flash_app")
        self.assertIn("nothing was written", job["result"]["message"])
        self.assertNotIn("record", job["result"])
        self.assertEqual(job["result"]["would_run"], ["flash-id", "write-flash", "verify-flash"])

    def test_unplugged_during_the_write(self) -> None:
        job = self.install(self.backup(), "unplugged")
        self.assertEqual(job["result"]["code"], "write_failed")
        self.assertEqual([s["state"] for s in job["stages"]], ["done", "done", "failed", "waiting"])

    def test_a_verify_that_does_not_match(self) -> None:
        job = self.install(self.backup(), "verify_fails")
        self.assertEqual(job["result"]["code"], "verify_failed")
        self.assertEqual([s["state"] for s in job["stages"]], ["done", "done", "done", "failed"])

    def test_another_flash_stops_before_the_write(self) -> None:
        job = self.install(self.backup(), "wrong_flash")
        self.assertEqual(job["result"]["code"], "wrong_flash")
        self.assertEqual([s["state"] for s in job["stages"]], ["done", "failed", "waiting", "waiting"])

    def test_an_image_changed_after_the_plan_stops_at_the_recheck(self) -> None:
        name = self.backup()
        ready = self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")
        image = self.data / "firmware" / "rc6" / "firmware.bin"
        image.write_bytes(fake_image(size=8192, version="tampered"))
        job = wait(self.flow, self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"]).id)
        self.assertEqual(job["result"]["code"], "image_not_verified")
        self.assertEqual([s["state"] for s in job["stages"]], ["failed", "waiting", "waiting", "waiting"])
        self.assertEqual(job["result"]["would_run"], [])

    def test_one_job_at_a_time_across_backups_and_installs(self) -> None:
        name = self.backup()
        install = self.flow.prepare_update("sim-x4pro-1", "rc6", name, "works")
        self.flow.read_s = 0.3
        backup = self.flow.prepare("sim-x4pro-1", "works")
        first = self.flow.start(backup["plan"]["id"], backup["plan"]["phrase"])
        with self.assertRaises(Refused) as caught:
            self.flow.start(install["plan"]["id"], install["plan"]["phrase"])
        self.assertEqual(caught.exception.code, "job_running")
        wait(self.flow, first.id)

    def test_outcomes_are_the_documented_ones(self) -> None:
        self.assertEqual(UPDATE_OUTCOMES, ("works", "unplugged", "verify_fails", "wrong_flash"))


class UpdateHttpTests(unittest.TestCase):
    server: ClassVar[HubServer]
    thread: ClassVar[threading.Thread]
    tmp: ClassVar[tempfile.TemporaryDirectory[str]]
    data: ClassVar[Path]

    @classmethod
    def setUpClass(cls) -> None:
        HubHandler.quiet = True
        cls.tmp = tempfile.TemporaryDirectory()
        cls.data = Path(cls.tmp.name)
        source = SimulatedSource("x4pro")
        ops = OperationsService(source=source)
        catalogue = Catalogue(None, cls.data)
        catalogue.import_folder(write_release(cls.data / "in" / "rc6", release_files()))
        flow = BackupFlow(source, cls.data, ops.journal, read_s=0.0, catalogue=catalogue)
        cls.server = HubServer(0, source, ops, None, catalogue, flow)
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()
        cls.tmp.cleanup()

    def call(self, method: str, path: str, body: dict[str, Any] | None = None) -> tuple[int, dict[str, Any]]:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=10)
        headers = {
            "Host": f"{HOST}:{self.server.port}",
            "Cookie": f"pocket_hub={self.server.token}",
            "Origin": f"http://{HOST}:{self.server.port}",
            "Content-Type": "application/json",
        }
        conn.request(method, path, json.dumps(body) if body is not None else None, headers)
        res = conn.getresponse()
        data = json.loads(res.read() or b"{}")
        conn.close()
        return res.status, data

    def follow(self, job_id: str) -> dict[str, Any]:
        for _ in range(500):
            _, answer = self.call("GET", f"/api/jobs/{job_id}")
            if answer["job"]["state"] != "running":
                return dict(answer["job"])
            threading.Event().wait(0.02)
        raise AssertionError("the job did not finish")

    def test_backup_then_install_through_the_api(self) -> None:
        self.assertEqual(self.call("GET", "/api/status")[1]["update"], "simulated")
        _, ready = self.call("POST", "/api/backup/prepare", {"device_id": "sim-x4pro-1"})
        status, started = self.call(
            "POST", "/api/backup/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.assertEqual(status, 202)
        backup = self.follow(started["job"]["id"])["result"]["record"]["file"]
        status, ready = self.call(
            "POST", "/api/update/prepare", {"device_id": "sim-x4pro-1", "tag": "rc6", "backup": backup}
        )
        self.assertEqual(status, 200)
        self.assertTrue(ready["ready"], ready)
        status, started = self.call(
            "POST", "/api/update/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.assertEqual(status, 202)
        job = self.follow(started["job"]["id"])
        self.assertEqual(job["result"]["code"], "flashed")
        self.assertNotIn(str(self.data), json.dumps(job))

    def test_backup_then_rollback_through_the_api(self) -> None:
        self.assertEqual(self.call("GET", "/api/status")[1]["rollback"], "simulated")
        _, ready = self.call("POST", "/api/backup/prepare", {"device_id": "sim-x4pro-1"})
        _, started = self.call(
            "POST", "/api/backup/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.follow(started["job"]["id"])  # within the same second as another test's: one file
        backup = self.call("GET", "/api/backups")[1]["records"][0]["file"]
        status, ready = self.call(
            "POST", "/api/rollback/prepare", {"device_id": "sim-x4pro-1", "backup": backup}
        )
        self.assertEqual(status, 200)
        self.assertTrue(ready["ready"], ready)
        status, started = self.call(
            "POST", "/api/rollback/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.assertEqual(status, 202)
        job = self.follow(started["job"]["id"])
        self.assertEqual((job["kind"], job["result"]["code"]), ("restore", "restored"))
        self.assertNotIn(str(self.data), json.dumps(job))
        status, answer = self.call("POST", "/api/rollback/prepare", {"device_id": "sim-x4pro-1", "backup": 3})
        self.assertEqual((status, answer["error"]), (409, "bad_request"))

    def test_bad_fields_are_refused(self) -> None:
        status, answer = self.call(
            "POST", "/api/update/prepare", {"device_id": 1, "tag": "rc6", "backup": ""}
        )
        self.assertEqual((status, answer["error"]), (409, "bad_request"))


if __name__ == "__main__":
    unittest.main()
