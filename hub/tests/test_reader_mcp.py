"""« MCP / My device » (Loop 025): the reader's MCP server over Wi-Fi, read-only.

Simulated mode runs against mcp_sim.SimulatedReader. The real path runs against a local HTTPS server
that stands in for the reader: a certificate made at test time with openssl (skipped when openssl is
missing), the same answers as the simulated reader, the pin checked by the Hub. No request leaves
this computer, and the owner's reader is never reached.
"""

from __future__ import annotations

import base64
import hashlib
import json
import os
import shutil
import ssl
import subprocess
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, ClassVar

from pocket_hub.mcp_link import (
    LinkError,
    PinnedHttps,
    Target,
    parse_pair_text,
    parse_pin,
    private_address,
    spki_sha256,
)
from pocket_hub.mcp_sim import SimulatedReader
from pocket_hub.operations import Refused
from pocket_hub.reader_mcp import READ_TOOLS, ReaderMcp
from pocket_hub.secret_store import OPENAI_API_KEY, READER_MCP_TOKEN, SecretError, SecretStore


def openssl() -> str | None:
    found = shutil.which("openssl")
    if found:
        return found
    git = Path(os.environ.get("PROGRAMFILES", "C:/Program Files")) / "Git" / "usr" / "bin" / "openssl.exe"
    return str(git) if git.is_file() else None


class StandIn(BaseHTTPRequestHandler):
    """A local HTTPS server answering like the reader (the simulated reader's answers)."""

    reader: ClassVar[SimulatedReader]
    hosts: ClassVar[list[str]] = []
    seen_auth: ClassVar[list[str]] = []

    def log_message(self, *_args: Any) -> None:
        pass

    def _answer(self, method: str) -> None:
        StandIn.hosts.append(self.headers.get("Host", ""))
        auth = self.headers.get("Authorization", "")
        StandIn.seen_auth.append(auth)
        token = auth[7:] if auth.startswith("Bearer ") else None
        length = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(length)) if length else None
        status, data = StandIn.reader.request(method, self.path, body, token)
        raw = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self) -> None:  # noqa: N802 (http.server names it)
        self._answer("GET")

    def do_POST(self) -> None:  # noqa: N802
        self._answer("POST")


class SimulatedTests(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.mcp = ReaderMcp(self.data, SecretStore(self.data, use_dpapi=False))

    def paired(self) -> None:
        self.mcp.pair(self.mcp.sim.code)
        self.assertTrue(self.mcp.view()["sim_waiting"])
        self.mcp.sim_decide(True)
        self.mcp.poll()

    def test_simulated_by_default_and_said_so(self) -> None:
        view = self.mcp.view()
        self.assertEqual((view["mode"], view["simulated"], view["real"]), ("simulated", True, False))
        self.assertIsNone(view["target"])
        self.assertEqual(view["scopes_asked"], ["read"])

    def test_pair_test_list_and_read(self) -> None:
        self.paired()
        view = self.mcp.view()
        self.assertTrue(view["paired"])
        self.assertEqual(view["token"]["scopes"], ["read"])
        status = self.mcp.test()["status"]
        self.assertEqual((status["reachable"], status["auth"]), (True, "accepted"))
        self.assertIn("0.7.0", status["server"])
        self.assertIn("15 minutes", status["instructions"])
        tools = self.mcp.list_tools()["tools"]
        self.assertEqual({t["name"] for t in tools}, set(READ_TOOLS))  # a read token sees read tools only
        answer = self.mcp.call("pb_read_note", {"path": "Projects/pocket-brain.md"})
        self.assertEqual((answer["simulated"], answer["real"], answer["error"]), (True, False, False))
        self.assertIn("project card", answer["text"])
        self.assertIn("Inbox", self.mcp.call("pb_list_places", {})["text"])

    def test_pairing_denied_expired_wrong_code(self) -> None:
        with self.assertRaises(Refused) as err:
            self.mcp.pair("AAAAAAAA" if self.mcp.sim.code != "AAAAAAAA" else "BBBBBBBB")
        self.assertEqual(err.exception.code, "pairing_refused")
        self.mcp.pair(self.mcp.sim.code)
        self.assertIsNotNone(self.mcp.poll()["pairing"])  # still pending
        self.mcp.sim_decide(False)
        with self.assertRaises(Refused) as err:
            self.mcp.poll()
        self.assertEqual(err.exception.code, "pairing_denied")
        self.mcp.sim_new_code()
        self.mcp.pair(self.mcp.sim.code)
        assert self.mcp.sim.pairing is not None
        self.mcp.sim.pairing["status"] = "expired"
        with self.assertRaises(Refused) as err:
            self.mcp.poll()
        self.assertEqual(err.exception.code, "pairing_expired")
        self.assertFalse(self.mcp.view()["paired"])

    def test_the_hub_stops_asking_after_the_readers_pairing_window(self) -> None:
        clock = [1000.0]
        mcp = ReaderMcp(self.data, SecretStore(self.data, use_dpapi=False), clock=lambda: clock[0])
        mcp.pair(mcp.sim.code)
        clock[0] += 60
        view = mcp.poll()
        self.assertIsNotNone(view["pairing"])
        self.assertEqual(view["pairing_seconds_left"], 65)  # the Hub's clock, not the browser's
        clock[0] += 70  # 130 s: past the reader's 120 s window
        with self.assertRaises(Refused) as err:
            mcp.poll()  # refused here, without asking the reader again
        self.assertEqual(err.exception.code, "pairing_expired")
        self.assertIsNone(mcp.view()["pairing"])

    def test_only_read_tools_and_known_arguments_are_sent(self) -> None:
        self.paired()
        for name in ("pb_capture_note", "pb_habit_log", "pb_habit_setup", "pb_habit_summary", "anything"):
            with self.subTest(name=name), self.assertRaises(Refused) as err:
                self.mcp.call(name, {"text": "x"})
            self.assertEqual(err.exception.code, "not_read_only")
        with self.assertRaises(Refused):
            self.mcp.call("pb_read_note", {"path": "x", "write": True})
        with self.assertRaises(Refused):
            self.mcp.call("pb_memory_search", {"query": "x", "limit": "many"})

    def test_a_tool_the_reader_does_not_mark_read_only_is_never_called(self) -> None:
        """reader-mcp/1 (agent B): callable needs the Hub's list AND readOnlyHint from the reader."""
        self.paired()
        self.mcp.list_tools()
        for tool in self.mcp.tools:
            if tool["name"] == "pb_read_note":
                tool["read_only"] = False  # as if the reader stopped marking it read-only
        with self.assertRaises(Refused) as err:
            self.mcp.call("pb_read_note", {"path": "Projects/pocket-brain.md"})
        self.assertEqual(err.exception.code, "not_read_only")

    def test_a_revoked_token_is_said_and_forgetting_names_it(self) -> None:
        self.paired()
        token_id = self.mcp.view()["token"]["id"]
        self.mcp.sim.revoke_all()
        self.assertEqual(self.mcp.test()["status"]["auth"], "refused")
        view = self.mcp.forget()
        self.assertEqual(view["revoke_on_reader"], token_id)
        self.assertFalse(view["paired"])

    def test_a_stopped_reader_is_unreachable(self) -> None:
        self.paired()
        self.mcp.sim.on = False
        status = self.mcp.test()["status"]
        self.assertEqual((status["reachable"], status["error"]), (False, "unreachable"))

    def test_the_simulated_token_is_never_stored_or_shown(self) -> None:
        self.paired()
        token = self.mcp._sim_token
        assert token
        self.mcp.test()
        self.mcp.list_tools()
        texts = [json.dumps(self.mcp.view()), json.dumps(self.mcp.call("pb_list_places", {}))]
        texts += [p.read_text(errors="replace") for p in self.data.rglob("*") if p.is_file()]
        for text in texts:
            self.assertNotIn(token, text)
        self.assertFalse(SecretStore(self.data, use_dpapi=False).has(READER_MCP_TOKEN))

    def test_real_mode_needs_an_address(self) -> None:
        self.mcp.set_mode("real")
        with self.assertRaises(Refused) as err:
            self.mcp.pair("ABCDEFGH")
        self.assertEqual(err.exception.code, "no_reader")


class LinkRulesTests(unittest.TestCase):
    def test_only_the_home_network(self) -> None:
        for good in ("192.168.1.42", "10.0.0.7", "172.20.1.1", "169.254.3.4"):
            self.assertEqual(private_address(good), good)
        for bad in (
            "8.8.8.8",
            "127.0.0.1",
            "172.32.0.1",
            "224.0.0.251",
            "0.0.0.0",  # noqa: S104 (refused, never bound)
            "::1",
            "fe80::1",
            "example.com",
        ):
            with self.subTest(bad=bad), self.assertRaises(LinkError):
                private_address(bad)
        self.assertEqual(private_address("127.0.0.1", allow_loopback=True), "127.0.0.1")

    def test_pair_text(self) -> None:
        pin = base64.urlsafe_b64encode(bytes(range(32))).decode().rstrip("=")
        parsed = parse_pair_text(
            f"pocketbrain://pair?host=pocketbrain.local&port=8765&code=abcd2345&pin={pin}&ip=192.168.1.42"
        )
        self.assertEqual(
            (parsed["host"], parsed["port"], parsed["code"], parsed["pin"], parsed["address"]),
            ("pocketbrain.local", 8765, "ABCD2345", bytes(range(32)), "192.168.1.42"),
        )
        for bad in (
            "https://pair?host=pocketbrain.local&port=8765&code=ABCD2345&pin=" + pin,
            "pocketbrain://pair?host=evil.com&port=8765&code=ABCD2345&pin=" + pin,
            "pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABC&pin=" + pin,
            "pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABCD2345&pin=short",
            f"pocketbrain://pair?host=pocketbrain.local&port=8765&code=ABCD2345&pin={pin}&ip=8.8.8.8",
        ):
            with self.subTest(bad=bad), self.assertRaises(LinkError):
                parse_pair_text(bad)

    def test_a_public_address_is_refused_before_any_connection(self) -> None:
        with self.assertRaises(LinkError) as err:
            PinnedHttps(Target("pocketbrain.local", "93.184.216.34", 8765, bytes(32)))
        self.assertEqual(err.exception.code, "not_on_the_home_network")

    def test_only_four_requests(self) -> None:
        link = PinnedHttps(Target("pocketbrain.local", "192.168.1.42", 8765, bytes(32)))
        for method, path in (
            ("GET", "/mcp"),
            ("POST", "/portal"),
            ("DELETE", "/pair"),
            ("GET", "/pair/../x"),
        ):
            with self.subTest(path=path), self.assertRaises(LinkError) as err:
                link.request(method, path)
            self.assertEqual(err.exception.code, "bad_path")


class SecretStoreTests(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)

    def test_names_are_fixed_and_entries_apart(self) -> None:
        store = SecretStore(self.data, use_dpapi=False)
        store.set(READER_MCP_TOKEN, "pbt_one")
        self.assertTrue(store.has(READER_MCP_TOKEN))
        self.assertFalse(store.has(OPENAI_API_KEY))
        with self.assertRaises(SecretError):
            store.set("anything", "x")
        self.assertEqual(store.get(READER_MCP_TOKEN), "pbt_one")
        self.assertTrue(store.forget(READER_MCP_TOKEN))
        self.assertIsNone(store.get(READER_MCP_TOKEN))

    @unittest.skipIf(os.name == "nt", "file modes are POSIX")
    def test_without_dpapi_the_file_is_private_and_says_not_encrypted(self) -> None:
        store = SecretStore(self.data, use_dpapi=False)
        store.set(READER_MCP_TOKEN, "pbt_one")
        mode = (self.data / "secrets" / "reader-mcp-token.secret").stat().st_mode & 0o777
        self.assertEqual(mode, 0o600)
        self.assertEqual(store.protection, "file-0600-not-encrypted")

    @unittest.skipUnless(os.name == "nt", "DPAPI is Windows's")
    def test_dpapi_protects_the_value_on_windows(self) -> None:
        store = SecretStore(self.data)
        self.assertEqual(store.protection, "dpapi-user")
        store.set(READER_MCP_TOKEN, "pbt_dpapi_value")
        raw = (self.data / "secrets" / "reader-mcp-token.secret").read_bytes()
        self.assertNotIn(b"pbt_dpapi_value", raw)
        self.assertEqual(store.get(READER_MCP_TOKEN), "pbt_dpapi_value")


class RealPathTests(unittest.TestCase):
    """The real path against a local HTTPS stand-in, with a certificate made here."""

    tmp: ClassVar[tempfile.TemporaryDirectory[str]]
    server: ClassVar[ThreadingHTTPServer]
    pin: ClassVar[bytes]

    @classmethod
    def setUpClass(cls) -> None:
        tool = openssl()
        if tool is None:
            raise unittest.SkipTest("openssl is not installed: the pinned HTTPS checks did not run")
        cls.tmp = tempfile.TemporaryDirectory()
        folder = Path(cls.tmp.name)
        key, cert = folder / "k.pem", folder / "c.pem"
        subprocess.run(  # noqa: S603 (a fixed argument list, in a test)
            [
                tool,
                "req",
                "-x509",
                "-newkey",
                "ec",
                "-pkeyopt",
                "ec_paramgen_curve:P-256",
                "-nodes",
                "-keyout",
                str(key),
                "-out",
                str(cert),
                "-days",
                "1",
                "-subj",
                "/CN=pocketbrain.local",
            ],
            check=True,
            capture_output=True,
        )
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(cert, key)
        StandIn.reader = SimulatedReader()
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), StandIn)
        cls.server.socket = context.wrap_socket(cls.server.socket, server_side=True)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()
        der = ssl.PEM_cert_to_DER_cert(cert.read_text())
        cls.pin = spki_sha256(der)

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()
        cls.tmp.cleanup()

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        StandIn.reader.revoke_all()
        StandIn.reader.new_code()
        StandIn.hosts.clear()
        StandIn.seen_auth.clear()
        self.mcp = ReaderMcp(self.data, SecretStore(self.data, use_dpapi=False), allow_loopback=True)
        self.mcp.set_mode("real")

    def configure(self, pin: bytes) -> None:
        text = base64.urlsafe_b64encode(pin).decode()
        port = self.server.server_address[1]
        self.mcp.configure(
            f"pocketbrain://pair?host=pocketbrain.local&port={port}&code={StandIn.reader.code}&pin={text}&ip=127.0.0.1"
        )

    def test_the_pin_is_the_openssl_public_key_hash(self) -> None:
        tool = openssl()
        assert tool
        cert = next(Path(self.tmp.name).glob("c.pem"))
        spki = subprocess.run(  # noqa: S603
            [tool, "x509", "-in", str(cert), "-pubkey", "-noout"], check=True, capture_output=True, text=True
        ).stdout
        der = base64.b64decode("".join(spki.strip().splitlines()[1:-1]))
        self.assertEqual(self.pin, hashlib.sha256(der).digest())
        self.assertEqual(parse_pin("sha256//" + base64.b64encode(self.pin).decode()), self.pin)

    def test_pair_and_read_over_pinned_https(self) -> None:
        self.configure(self.pin)
        self.mcp.pair(StandIn.reader.code)
        StandIn.reader.decide(True)
        view = self.mcp.poll()
        self.assertTrue(view["paired"])
        self.assertEqual(view["protection"], "file-0600-not-encrypted")
        self.assertEqual(self.mcp.test()["status"]["auth"], "accepted")
        answer = self.mcp.call("pb_memory_search", {"query": "portal"})
        self.assertEqual((answer["real"], answer["simulated"]), (True, False))
        self.assertIn("Inbox/idea.md", answer["text"])
        port = self.server.server_address[1]
        self.assertTrue(all(h == f"pocketbrain.local:{port}" for h in StandIn.hosts))
        # The token is kept by the store, and sent only in the Authorization header to the reader.
        token = SecretStore(self.data, use_dpapi=False).get(READER_MCP_TOKEN)
        assert token
        self.assertIn(f"Bearer {token}", StandIn.seen_auth)
        for path in self.data.rglob("*"):
            if path.is_file() and path.suffix != ".secret":
                self.assertNotIn(token, path.read_text(errors="replace"), path.name)
        self.assertNotIn(token, json.dumps(self.mcp.view()))
        self.assertNotIn(token, json.dumps(answer))

    def test_a_wrong_pin_sends_nothing(self) -> None:
        self.configure(hashlib.sha256(b"another reader").digest())
        before = len(StandIn.hosts)
        with self.assertRaises(Refused) as err:
            self.mcp.pair(StandIn.reader.code)
        self.assertEqual(err.exception.code, "wrong_pin")
        self.assertEqual(len(StandIn.hosts), before)  # no request reached the server

    def test_a_new_key_drops_the_old_token(self) -> None:
        self.configure(self.pin)
        self.mcp.pair(StandIn.reader.code)
        StandIn.reader.decide(True)
        self.mcp.poll()
        self.configure(hashlib.sha256(b"a reader made a new identity").digest())
        self.assertFalse(self.mcp.view()["paired"])
        self.assertFalse(SecretStore(self.data, use_dpapi=False).has(READER_MCP_TOKEN))


class HttpTests(unittest.TestCase):
    """/api/mcp/* through the real server, simulated reader: the token never leaves the Hub."""

    def setUp(self) -> None:
        from pocket_hub.devices import SimulatedSource
        from pocket_hub.operations import OperationsService
        from pocket_hub.server import HubHandler, HubServer

        HubHandler.quiet = True
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.mcp = ReaderMcp(self.data, SecretStore(self.data, use_dpapi=False))
        source = SimulatedSource("x4pro")
        self.server = HubServer(0, source, OperationsService(source=source), reader_mcp=self.mcp)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.answers: list[str] = []

    def call(self, method: str, path: str, body: dict[str, Any] | None = None) -> tuple[int, dict[str, Any]]:
        import http.client

        from pocket_hub.server import HOST

        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=10)
        headers = {
            "Host": f"{HOST}:{self.server.port}",
            "Cookie": f"pocket_hub={self.server.token}",
            "Content-Type": "application/json",
            "Origin": f"http://{HOST}:{self.server.port}",
        }
        conn.request(method, path, json.dumps(body) if body is not None else None, headers)
        res = conn.getresponse()
        raw = res.read()
        conn.close()
        self.answers.append(raw.decode("utf-8", "replace"))
        return res.status, json.loads(raw or b"{}")

    def test_simulated_flow_over_http_and_the_token_never_in_an_answer(self) -> None:
        status = self.call("GET", "/api/status")[1]
        self.assertEqual(status["reader_mcp"], "simulated")
        view = self.call("GET", "/api/mcp")[1]
        self.assertEqual(self.call("POST", "/api/mcp/pair", {"code": view["sim_code"]})[0], 200)
        self.assertEqual(self.call("POST", "/api/mcp/sim/approve", {})[0], 200)
        code, view = self.call("POST", "/api/mcp/poll", {})
        self.assertTrue(view["paired"])
        self.assertEqual(self.call("POST", "/api/mcp/test", {})[1]["status"]["auth"], "accepted")
        self.assertEqual(len(self.call("POST", "/api/mcp/tools", {})[1]["tools"]), 4)
        code, answer = self.call(
            "POST", "/api/mcp/call", {"name": "pb_list_notes", "arguments": {"folder": "Inbox"}}
        )
        self.assertEqual(code, 200)
        self.assertTrue(answer["answer"]["simulated"])
        code, refused = self.call(
            "POST", "/api/mcp/call", {"name": "pb_capture_note", "arguments": {"text": "x"}}
        )
        self.assertEqual((code, refused["error"]), (403, "not_read_only"))
        self.assertEqual(self.call("POST", "/api/mcp/erase", {})[0], 404)
        self.assertEqual(
            self.call("POST", "/api/mcp/call", {"name": "pb_read_note", "arguments": []})[0],
            409,  # the Hub's usual answer to a malformed request
        )
        token = self.mcp._sim_token
        assert token
        self.call("GET", "/api/mcp")
        self.call("GET", "/api/journal")
        for raw in self.answers:
            self.assertNotIn(token, raw)
            self.assertNotIn("pbt_", raw)
        forgot = self.call("POST", "/api/mcp/forget", {})[1]
        self.assertTrue(forgot["revoke_on_reader"])

    def test_real_mode_refuses_a_public_address_over_http(self) -> None:
        self.assertEqual(self.call("POST", "/api/mcp/mode", {"mode": "real"})[1]["mode"], "real")
        code, answer = self.call(
            "POST",
            "/api/mcp/configure",
            {"address": "8.8.8.8", "port": 8765, "pin": base64.b64encode(bytes(32)).decode()},
        )
        self.assertEqual((code, answer["error"]), (400, "not_on_the_home_network"))
        self.assertEqual(self.call("POST", "/api/mcp/mode", {"mode": "usb"})[0], 409)  # there is no USB path

    def test_no_mcp_when_the_hub_has_none(self) -> None:
        self.server.reader_mcp = None
        self.assertEqual(self.call("GET", "/api/status")[1]["reader_mcp"], "off")
        self.assertEqual(self.call("POST", "/api/mcp/test", {})[0], 404)


if __name__ == "__main__":
    unittest.main()
