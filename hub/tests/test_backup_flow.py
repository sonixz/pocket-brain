"""The page's backup workflow (Loop 020): simulated readers and a simulated esptool, real files.

Nothing here starts a program or opens a port: SimulatedEsptool answers like esptool 5.3.0.
"""

from __future__ import annotations

import http.client
import json
import tempfile
import threading
import time
import unittest
from pathlib import Path
from typing import Any, ClassVar

from pocket_hub.backup_flow import NEEDED_BYTES, OUTCOMES, BackupFlow, SimulatedEsptool
from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import FLASH_SIZE, Journal, OperationsService, Refused
from pocket_hub.server import HOST, HubHandler, HubServer

NOW = 1_800_000_000.0


def wait(flow: BackupFlow, job_id: str) -> dict[str, Any]:
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        job = flow.job_json(job_id)
        if job["state"] != "running":
            return job
        time.sleep(0.02)
    raise AssertionError("the job did not finish")


class FlowBase(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.source = SimulatedSource("x4pro")
        self.journal = Journal()
        self.free = 10 * NEEDED_BYTES
        self.flow = BackupFlow(
            self.source,
            self.data,
            self.journal,
            clock=lambda: NOW,
            read_s=0.0,
            free_bytes=lambda _p: self.free,
        )

    def run_backup(self, outcome: str = "works") -> dict[str, Any]:
        ready = self.flow.prepare("sim-x4pro-1", outcome)
        self.assertTrue(ready["ready"], ready)
        job = self.flow.start(ready["plan"]["id"], ready["plan"]["phrase"])
        return wait(self.flow, job.id)

    def events(self) -> list[str]:
        return [e["event"] for e in self.journal.entries()]


class PrecheckTests(FlowBase):
    def test_all_pass_and_a_plan_comes_with_its_phrase(self) -> None:
        ready = self.flow.prepare("sim-x4pro-1", "works")
        self.assertEqual(
            [c["id"] for c in ready["checks"]],
            [
                "reader_found",
                "port_free",
                "reader_is_x4pro",
                "esptool",
                "folder_ready",
                "free_space",
                "no_job",
            ],
        )
        self.assertTrue(all(c["ok"] for c in ready["checks"]))
        self.assertTrue(ready["plan"]["phrase"].startswith("backup sim-x4pro-1 "))
        self.assertIn("simulated esptool", ready["checks"][3]["found"])
        self.assertEqual(self.events(), ["planned"])

    def test_no_reader_busy_port_or_full_disk_give_no_plan(self) -> None:
        self.source.set_scenario("none")
        self.assertNotIn("plan", self.flow.prepare("sim-x4pro-1", "works"))
        self.source.set_scenario("busy")
        failed = [c["id"] for c in self.flow.prepare("sim-x4pro-1", "works")["checks"] if not c["ok"]]
        self.assertEqual(failed, ["port_free"])
        self.source.set_scenario("x4pro")
        self.free = NEEDED_BYTES - 1
        failed = [c["id"] for c in self.flow.prepare("sim-x4pro-1", "works")["checks"] if not c["ok"]]
        self.assertEqual(failed, ["free_space"])
        self.assertEqual(self.events(), ["refused"] * 3)

    def test_unknown_outcome_is_refused(self) -> None:
        with self.assertRaises(Refused):
            self.flow.prepare("sim-x4pro-1", "erase")


class JobTests(FlowBase):
    def test_a_good_backup_is_kept_read_only_with_its_record(self) -> None:
        job = self.run_backup()
        self.assertEqual(job["state"], "done", job)
        self.assertEqual([s["state"] for s in job["stages"]], ["done"] * 4)
        record = job["result"]["record"]
        self.assertTrue(record["ok"] and record["present"] and record["read_only"])
        self.assertEqual(record["bytes"], FLASH_SIZE)
        folder = self.data / "simulated" / "backups"
        kept = sorted(p.name for p in folder.iterdir())
        self.assertEqual(len(kept), 2, kept)  # one dump, one record
        for name in kept:
            self.assertEqual((folder / name).stat().st_mode & 0o222, 0, name)
        self.assertFalse((self.data / "backups").exists(), "simulated files never go where real ones go")
        self.assertEqual(self.events(), ["planned", "confirmed", "executed"])
        self.assertEqual(self.flow.listing()["records"][0]["sha256"], record["sha256"])

    def test_a_wrong_phrase_starts_nothing(self) -> None:
        ready = self.flow.prepare("sim-x4pro-1", "works")
        with self.assertRaises(Refused) as caught:
            self.flow.start(ready["plan"]["id"], "backup")
        self.assertEqual(caught.exception.code, "wrong_phrase")
        self.assertEqual(list((self.data / "simulated" / "backups").glob("*.bin")), [])

    def test_unplugged_during_the_second_read_keeps_no_file(self) -> None:
        job = self.run_backup("unplugged")
        self.assertEqual((job["state"], job["result"]["code"]), ("failed", "read_failed"))
        self.assertEqual([s["state"] for s in job["stages"]], ["done", "done", "failed", "waiting"])
        self.assertEqual(list((self.data / "simulated" / "backups").glob("*.bin")), [])

    def test_two_reads_that_differ_are_both_kept_read_only_and_no_record(self) -> None:
        job = self.run_backup("reads_differ")
        self.assertEqual(job["result"]["code"], "reads_differ")
        self.assertNotIn(str(self.data), json.dumps(job), "the page never learns where files are")
        bins = list((self.data / "simulated" / "backups").glob("*.bin"))
        self.assertEqual(len(bins), 2)
        self.assertEqual(self.flow.listing()["records"], [])

    def test_another_flash_stops_at_the_first_step(self) -> None:
        job = self.run_backup("wrong_flash")
        self.assertEqual(job["result"]["code"], "wrong_flash")
        self.assertEqual([s["state"] for s in job["stages"]], ["failed", "waiting", "waiting", "waiting"])

    def test_a_reader_booting_app1_is_kept_but_marked_failed(self) -> None:
        job = self.run_backup("boots_app1")
        self.assertEqual(job["result"]["code"], "backup_check_failed")
        self.assertEqual(job["stages"][-1]["state"], "failed")
        self.assertFalse(job["result"]["record"]["ok"])

    def test_one_job_at_a_time(self) -> None:
        self.flow.read_s = 0.3
        first = self.flow.prepare("sim-x4pro-1", "works")
        job = self.flow.start(first["plan"]["id"], first["plan"]["phrase"])
        second = self.flow.prepare("sim-x4pro-1", "works")
        self.assertEqual([c["id"] for c in second["checks"] if not c["ok"]], ["no_job"])
        wait(self.flow, job.id)

    def test_every_outcome_ends(self) -> None:
        for outcome in OUTCOMES:
            with self.subTest(outcome):
                self.flow.clock = lambda o=outcome: NOW + OUTCOMES.index(o)  # type: ignore[misc]
                self.assertIn(self.run_backup(outcome)["state"], {"done", "failed"})

    def test_the_simulated_esptool_never_runs_a_program(self) -> None:
        runner = SimulatedEsptool()
        self.assertEqual(runner.run(["esptool", "version"], 1).code, 0)
        self.assertEqual(runner.run(["esptool", "erase-flash"], 1).code, 2)


class HttpTests(unittest.TestCase):
    tmp: ClassVar[tempfile.TemporaryDirectory[str]]
    flow: ClassVar[BackupFlow]
    server: ClassVar[HubServer]

    @classmethod
    def setUpClass(cls) -> None:
        HubHandler.quiet = True
        cls.tmp = tempfile.TemporaryDirectory()
        source = SimulatedSource("x4pro")
        ops = OperationsService(source=source)
        cls.flow = BackupFlow(source, Path(cls.tmp.name), ops.journal, read_s=0.0)
        cls.server = HubServer(0, source, ops, backups=cls.flow)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()
        cls.tmp.cleanup()

    def call(self, method: str, path: str, body: Any = None, origin: bool = True) -> tuple[int, Any]:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        headers = {"Host": f"{HOST}:{self.server.port}", "Cookie": f"pocket_hub={self.server.token}"}
        if method == "POST":
            headers["Content-Type"] = "application/json"
            if origin:
                headers["Origin"] = f"http://{HOST}:{self.server.port}"
        conn.request(method, path, json.dumps(body) if body is not None else None, headers)
        res = conn.getresponse()
        data = json.loads(res.read() or b"{}")
        conn.close()
        return res.status, data

    def test_prepare_start_follow_and_list(self) -> None:
        status, ready = self.call(
            "POST", "/api/backup/prepare", {"device_id": "sim-x4pro-1", "outcome": "works"}
        )
        self.assertEqual(status, 200)
        status, started = self.call(
            "POST", "/api/backup/start", {"plan_id": ready["plan"]["id"], "phrase": ready["plan"]["phrase"]}
        )
        self.assertEqual(status, 202)
        job = wait(self.flow, started["job"]["id"])
        status, seen = self.call("GET", f"/api/backup/jobs/{job['id']}")
        self.assertEqual((status, seen["job"]["state"]), (200, "done"))
        status, listing = self.call("GET", "/api/backups")
        self.assertEqual(listing["folder"], "simulated/backups")
        text = json.dumps(listing)
        self.assertNotIn(self.tmp.name, text, "the page never learns where files are")
        self.assertEqual(self.call("GET", "/api/status")[1]["backup"], "simulated")
        self.assertEqual(self.call("GET", "/api/status")[1]["hardware_actions"], "disabled")

    def test_refusals(self) -> None:
        self.assertEqual(self.call("GET", "/api/backup/jobs/nope")[0], 404)
        status, err = self.call("POST", "/api/backup/start", {"plan_id": "x" * 64, "phrase": "backup"})
        self.assertEqual((status, err["error"]), (404, "unknown_plan"))
        status, ready = self.call("POST", "/api/backup/prepare", {"device_id": "sim-x4pro-1"})
        status, err = self.call("POST", "/api/backup/start", {"plan_id": ready["plan"]["id"], "phrase": "no"})
        self.assertEqual((status, err["error"]), (409, "wrong_phrase"))
        self.assertEqual(self.call("POST", "/api/backup/prepare", {"device_id": 1})[0], 409)
        self.assertEqual(self.call("POST", "/api/backup/prepare", {"device_id": "x"}, origin=False)[0], 403)


if __name__ == "__main__":
    unittest.main()
