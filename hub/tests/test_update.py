"""The update assistant (RC5 -> RC6) and the firmware endpoints, through real HTTP and a fake GitHub."""

from __future__ import annotations

import http.client
import json
import tempfile
import threading
import unittest
from pathlib import Path
from typing import Any

from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import OperationsService
from pocket_hub.releases import Catalogue
from pocket_hub.server import HOST, HubHandler, HubServer
from pocket_hub.update import CHECK_IDS, prechecks, release_of
from pocket_hub.usb import UsbLister

from .fakes_firmware import FakeTransport, fake_image, release_files, sha

NOW = 1_800_000_000
BACKUP = "b" * 64


def verified_release(**override: Any) -> dict[str, Any]:
    image = fake_image()
    release = {
        "tag": "rc6",
        "image_bytes": len(image),
        "image_sha256": sha(image),
        "compatible": True,
        "upgrade_from": ["rc5"],
    }
    release.update(override)
    return release


class ReleaseOfTests(unittest.TestCase):
    def test_reads_the_release_in_the_firmware_text(self) -> None:
        self.assertEqual(release_of("Pocket Brain RC5 (0.6.0)"), "rc5")
        self.assertEqual(release_of("Pocket Brain rc2.1"), "rc2.1")
        self.assertEqual(release_of("unknown"), "")
        self.assertEqual(release_of(""), "")


class PrecheckTests(unittest.TestCase):
    def setUp(self) -> None:
        self.device = SimulatedSource("x4pro").devices()[0]

    def result(self, **kw: Any) -> dict[str, Any]:
        args: dict[str, Any] = {
            "device": self.device,
            "release": verified_release(),
            "backup_sha256": BACKUP,
            "backup_taken_at": NOW - 60,
            "now": NOW,
        }
        args.update(kw)
        return prechecks(**args)

    def failed(self, **kw: Any) -> list[str]:
        return [c["id"] for c in self.result(**kw)["checks"] if not c["ok"]]

    def test_rc5_to_rc6_with_a_fresh_backup_is_ready(self) -> None:
        out = self.result()
        self.assertEqual([c["id"] for c in out["checks"]], list(CHECK_IDS))
        self.assertTrue(out["ready"])
        self.assertEqual((out["from"], out["to"]), ("rc5", "rc6"))
        self.assertEqual(out["request"]["kind"], "flash_app")
        self.assertEqual(out["request"]["image_sha256"], verified_release()["image_sha256"])

    def test_every_missing_condition_is_named_and_no_request_is_given(self) -> None:
        cases: dict[str, dict[str, Any]] = {
            "device": {"device": None},
            "release_verified": {"release": None},
            "release_compatible": {"release": verified_release(compatible=False)},
            "upgrade_path": {"release": verified_release(upgrade_from=["rc4"])},
            "not_same": {"release": verified_release(tag="rc5", upgrade_from=["rc5"])},
            "backup": {"backup_sha256": ""},
        }
        for check_id, kw in cases.items():
            with self.subTest(check_id):
                out = self.result(**kw)
                self.assertIn(check_id, self.failed(**kw))
                self.assertFalse(out["ready"])
                self.assertNotIn("request", out)

    def test_an_old_or_future_backup_fails(self) -> None:
        self.assertIn("backup", self.failed(backup_taken_at=NOW - 25 * 3600))
        self.assertIn("backup", self.failed(backup_taken_at=NOW + 60))

    def test_a_reader_in_download_mode_has_no_known_firmware(self) -> None:
        device = SimulatedSource("download").devices()[0]
        self.assertEqual(self.failed(device=device), ["running", "upgrade_path", "not_same"])

    def test_a_release_with_a_problem_on_disk_fails(self) -> None:
        self.assertIn("release_verified", self.failed(release={"tag": "rc6", "problem": "digest_mismatch"}))


class EndpointTests(unittest.TestCase):
    def setUp(self) -> None:
        HubHandler.quiet = True
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.net = FakeTransport({"rc6": release_files(tag="rc6")})
        self.catalogue = Catalogue(self.net, Path(self.tmp.name))
        source = SimulatedSource("x4pro")
        ops = OperationsService(source=source, clock=lambda: NOW)
        self.server = HubServer(0, source, ops, UsbLister(None), self.catalogue)
        thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def call(self, method: str, path: str, body: Any = None) -> tuple[int, Any]:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        origin = f"http://{HOST}:{self.server.port}"
        headers = {"Host": f"{HOST}:{self.server.port}", "Cookie": f"pocket_hub={self.server.token}"}
        payload = None
        if method == "POST":
            headers.update({"Content-Type": "application/json", "Origin": origin})
            payload = json.dumps(body or {}).encode()
        conn.request(method, path, body=payload, headers=headers)
        res = conn.getresponse()
        data = json.loads(res.read())
        conn.close()
        return res.status, data

    def test_status_says_where_releases_come_from(self) -> None:
        self.assertEqual(self.call("GET", "/api/status")[1]["releases"], "github")

    def test_list_download_check_plan_and_dry_run(self) -> None:
        status, listed = self.call("GET", "/api/releases")
        self.assertEqual((status, listed["releases"][0]["tag"]), (200, "rc6"))
        status, got = self.call("POST", "/api/releases/download", {"tag": "rc6"})
        self.assertEqual(status, 200, got)
        self.assertTrue(got["release"]["compatible"])
        self.assertEqual(self.call("GET", "/api/firmware")[1]["releases"][0]["tag"], "rc6")

        status, check = self.call(
            "POST",
            "/api/update/check",
            {"device_id": "sim-x4pro-1", "tag": "rc6", "backup_sha256": BACKUP, "backup_taken_at": NOW - 60},
        )
        self.assertEqual(status, 200)
        self.assertTrue(check["ready"], check)
        status, planned = self.call("POST", "/api/plans", check["request"])
        self.assertEqual(status, 201, planned)
        plan = planned["plan"]
        self.call("POST", f"/api/plans/{plan['id']}/confirm", {"phrase": plan["phrase"]})
        status, run = self.call("POST", f"/api/plans/{plan['id']}/execute", {})
        self.assertEqual(status, 200)
        self.assertFalse(run["result"]["executed"])
        self.assertEqual(run["result"]["code"], "hardware_disabled")

    def test_a_typed_digest_is_refused_once_a_catalogue_exists(self) -> None:
        status, body = self.call(
            "POST",
            "/api/plans",
            {
                "kind": "flash_app",
                "device_id": "sim-x4pro-1",
                "image_sha256": "c" * 64,
                "image_size": 4096,
                "backup_sha256": BACKUP,
                "backup_taken_at": NOW - 60,
            },
        )
        self.assertEqual((status, body["error"]), (409, "image_not_verified"))

    def test_download_needs_the_origin_and_a_string_tag(self) -> None:
        self.assertEqual(self.call("POST", "/api/releases/download", {"tag": 6})[0], 409)

    def test_check_refuses_bad_types(self) -> None:
        status, body = self.call("POST", "/api/update/check", {"device_id": 1, "tag": "rc6"})
        self.assertEqual((status, body["error"]), (409, "bad_request"))


if __name__ == "__main__":
    unittest.main()
