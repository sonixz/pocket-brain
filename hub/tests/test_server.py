"""The local server, through real HTTP requests on 127.0.0.1."""

from __future__ import annotations

import http.client
import json
import threading
import unittest
from typing import Any

from pocket_hub.devices import SCENARIOS, SimulatedSource
from pocket_hub.operations import OperationsService
from pocket_hub.server import HOST, HubHandler, HubServer


class ServerTests(unittest.TestCase):
    server: HubServer
    thread: threading.Thread

    @classmethod
    def setUpClass(cls) -> None:
        HubHandler.quiet = True
        source = SimulatedSource("x4pro")
        cls.server = HubServer(0, source, OperationsService(source=source))
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()

    def setUp(self) -> None:
        self.server.source.set_scenario("x4pro")

    def request(
        self,
        method: str,
        path: str,
        body: Any = None,
        *,
        auth: bool = True,
        host: str | None = None,
        origin: str | None = "default",
        ctype: str = "application/json",
    ) -> tuple[int, dict[str, str], bytes]:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        headers = {"Host": host or f"{HOST}:{self.server.port}"}
        if auth:
            headers["Cookie"] = f"pocket_hub={self.server.token}"
        if method == "POST":
            headers["Content-Type"] = ctype
            if origin == "default":
                origin = f"http://{HOST}:{self.server.port}"
            if origin is not None:
                headers["Origin"] = origin
        data = None if body is None else json.dumps(body).encode()
        conn.request(method, path, body=data, headers=headers)
        res = conn.getresponse()
        out = (res.status, {k.lower(): v for k, v in res.getheaders()}, res.read())
        conn.close()
        return out

    def get_json(self, path: str) -> Any:
        status, _, body = self.request("GET", path)
        self.assertEqual(status, 200, body)
        return json.loads(body)

    # --- listening and authentication -----------------------------------------

    def test_listens_on_loopback_only(self) -> None:
        self.assertEqual(self.server.server_address[0], "127.0.0.1")
        self.assertTrue(self.server.url.startswith(f"http://127.0.0.1:{self.server.port}/?t="))

    def test_token_is_random_per_launch(self) -> None:
        source = SimulatedSource()
        other = HubServer(0, source, OperationsService(source=source))
        try:
            self.assertNotEqual(other.token, self.server.token)
            self.assertGreaterEqual(len(other.token), 40)
        finally:
            other.server_close()

    def test_api_needs_token(self) -> None:
        for path in ("/api/status", "/api/devices", "/api/scenarios", "/api/journal"):
            status, _, _ = self.request("GET", path, auth=False)
            self.assertEqual(status, 401, path)
        for path in ("/api/plans", "/api/scenario", "/api/plans/x/confirm"):
            status, _, _ = self.request("POST", path, {}, auth=False)
            self.assertEqual(status, 401, path)

    def test_wrong_token_refused(self) -> None:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        conn.request(
            "GET",
            "/api/status",
            headers={"Host": f"{HOST}:{self.server.port}", "Authorization": "Bearer nope"},
        )
        self.assertEqual(conn.getresponse().status, 401)
        conn.close()

    def test_bearer_token_accepted(self) -> None:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        conn.request(
            "GET",
            "/api/status",
            headers={
                "Host": f"{HOST}:{self.server.port}",
                "Authorization": f"Bearer {self.server.token}",
            },
        )
        self.assertEqual(conn.getresponse().status, 200)
        conn.close()

    def test_link_sets_strict_cookie_and_drops_token_from_url(self) -> None:
        status, headers, _ = self.request("GET", f"/?t={self.server.token}", auth=False)
        self.assertEqual(status, 303)
        self.assertEqual(headers["location"], "/")
        cookie = headers["set-cookie"]
        for part in ("HttpOnly", "SameSite=Strict", "Path=/", f"pocket_hub={self.server.token}"):
            self.assertIn(part, cookie)

    def test_page_without_token_is_401(self) -> None:
        status, _, body = self.request("GET", "/", auth=False)
        self.assertEqual(status, 401)
        self.assertIn(b"printed in the terminal", body)
        status, _, _ = self.request("GET", "/?t=wrong", auth=False)
        self.assertEqual(status, 401)

    def test_wrong_host_is_421(self) -> None:
        for host in ("evil.example:8780", f"192.168.1.10:{self.server.port}", "127.0.0.1:1"):
            status, _, _ = self.request("GET", "/api/status", host=host)
            self.assertEqual(status, 421, host)
            status, _, _ = self.request("POST", "/api/scenario", {"name": "none"}, host=host)
            self.assertEqual(status, 421, host)
        status, _, _ = self.request("GET", "/api/status", host=f"localhost:{self.server.port}")
        self.assertEqual(status, 200)

    def test_cross_origin_post_refused(self) -> None:
        for origin in (None, "http://evil.example", "null", f"https://{HOST}:{self.server.port}"):
            status, _, _ = self.request("POST", "/api/scenario", {"name": "none"}, origin=origin)
            self.assertEqual(status, 403, origin)
        self.assertEqual(self.server.source.scenario, "x4pro")

    def test_post_needs_json_content_type(self) -> None:
        status, _, _ = self.request("POST", "/api/scenario", {"name": "none"}, ctype="text/plain")
        self.assertEqual(status, 415)

    def test_other_methods_refused(self) -> None:
        for method in ("PUT", "DELETE", "PATCH"):
            status, _, _ = self.request(method, "/api/status")
            self.assertEqual(status, 405)

    def test_security_headers(self) -> None:
        _, headers, _ = self.request("GET", "/api/status")
        csp = headers["content-security-policy"]
        self.assertIn("default-src 'none'", csp)
        self.assertIn("connect-src 'self'", csp)
        self.assertEqual(headers["x-content-type-options"], "nosniff")
        self.assertEqual(headers["cache-control"], "no-store")

    # --- pages and API ----------------------------------------------------------

    def test_page_and_assets_have_no_external_reference(self) -> None:
        status, _, page = self.request("GET", "/")
        self.assertEqual(status, 200)
        self.assertIn(b"Hardware actions are disabled in this version.", page)
        for path in ("/static/app.js", "/static/style.css"):
            status, _, body = self.request("GET", path)
            self.assertEqual(status, 200)
            page += body
        for needle in (b"http://", b"https://", b"//cdn", b"@import"):
            self.assertNotIn(needle, page)

    def test_status_says_hardware_disabled(self) -> None:
        status = self.get_json("/api/status")
        self.assertEqual(status["hardware_actions"], "disabled")
        self.assertEqual(status["device_source"], "simulated")

    def test_every_scenario_lists_its_devices(self) -> None:
        for name, (_, devices) in SCENARIOS.items():
            status, _, _ = self.request("POST", "/api/scenario", {"name": name})
            self.assertEqual(status, 200)
            data = self.get_json("/api/devices")
            self.assertEqual(data["scenario"], name)
            self.assertEqual([d["id"] for d in data["devices"]], [d.id for d in devices])
            for d in data["devices"]:
                self.assertEqual(d["simulated"], "yes")
        status, _, _ = self.request("POST", "/api/scenario", {"name": "nope"})
        self.assertEqual(status, 409)

    def test_plan_confirm_execute_over_http(self) -> None:
        status, _, body = self.request("POST", "/api/plans", {"kind": "backup", "device_id": "sim-x4pro-1"})
        self.assertEqual(status, 201, body)
        plan = json.loads(body)["plan"]
        status, _, _ = self.request("POST", f"/api/plans/{plan['id']}/execute", {})
        self.assertEqual(status, 409)  # not confirmed
        status, _, body = self.request("POST", "/api/plans", {"kind": "backup", "device_id": "sim-x4pro-1"})
        plan = json.loads(body)["plan"]
        status, _, _ = self.request("POST", f"/api/plans/{plan['id']}/confirm", {"phrase": "x"})
        self.assertEqual(status, 409)
        status, _, _ = self.request("POST", f"/api/plans/{plan['id']}/confirm", {"phrase": plan["phrase"]})
        self.assertEqual(status, 200)
        status, _, body = self.request("POST", f"/api/plans/{plan['id']}/execute", {})
        self.assertEqual(status, 200)
        result = json.loads(body)["result"]
        self.assertFalse(result["executed"])
        self.assertEqual(result["code"], "hardware_disabled")
        journal = self.get_json("/api/journal")
        self.assertTrue(journal["chain_ok"])
        self.assertEqual(journal["entries"][-1]["event"], "dry_run")

    def test_erase_cannot_be_planned(self) -> None:
        status, _, body = self.request("POST", "/api/plans", {"kind": "erase", "device_id": "sim-x4pro-1"})
        self.assertEqual(status, 409)
        self.assertEqual(json.loads(body)["error"], "unknown_operation")

    def test_bad_bodies(self) -> None:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        headers = {
            "Host": f"{HOST}:{self.server.port}",
            "Origin": f"http://{HOST}:{self.server.port}",
            "Cookie": f"pocket_hub={self.server.token}",
            "Content-Type": "application/json",
        }
        conn.request("POST", "/api/plans", body=b"{not json", headers=headers)
        self.assertEqual(conn.getresponse().status, 400)
        conn.close()
        status, _, _ = self.request("POST", "/api/plans", ["a"])
        self.assertEqual(status, 400)
        status, _, _ = self.request("POST", "/api/plans", {"x": "y" * 20000})
        self.assertEqual(status, 413)


if __name__ == "__main__":
    unittest.main()
