"""The Hub's local web server: 127.0.0.1 only, one token per launch.

Defences, all on by default and none optional:

- The listening address is the constant ``HOST``. There is no option to listen
  anywhere else.
- Every request but the static page shell needs the launch token, as an
  HttpOnly SameSite=Strict cookie (set once from the printed link) or as an
  ``Authorization: Bearer`` header. Compared in constant time.
- The ``Host`` header must name this server (against DNS rebinding): 421.
- A POST must carry ``Origin`` of this server and ``Content-Type:
  application/json`` (against cross-site requests from other pages): 403/415.
- A strict Content-Security-Policy; no request to another host. The page's
  files, its typeface included, come from this server only.
- On Windows the socket is bound with SO_EXCLUSIVEADDRUSE, so no other program
  can bind the same port.
"""

from __future__ import annotations

import hmac
import json
import secrets
import socket
import sys
from http import HTTPStatus
from http.cookies import CookieError, SimpleCookie
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, ClassVar
from urllib.parse import parse_qs, urlsplit

from . import __version__
from .backup_flow import BackupFlow
from .devices import SimulatedSource
from .firmware import BadRelease
from .mydevice import MyDevice
from .operations import OperationRequest, OperationsService, Refused, rules
from .reader_mcp import ReaderMcp
from .releases import Catalogue
from .update import prechecks
from .usb import UsbLister

HOST = "127.0.0.1"
DEFAULT_PORT = 8780
COOKIE = "pocket_hub"
MAX_BODY = 16 * 1024
WEB_DIR = Path(__file__).resolve().parent / "web"
# The only files the server gives out, by exact address. Nothing else under web/ is reachable.
STATIC = {
    "/static/app.js": ("app.js", "text/javascript; charset=utf-8"),
    "/static/core.mjs": ("core.mjs", "text/javascript; charset=utf-8"),
    "/static/strings.mjs": ("strings.mjs", "text/javascript; charset=utf-8"),
    "/static/style.css": ("style.css", "text/css; charset=utf-8"),
    "/static/icon.svg": ("icon.svg", "image/svg+xml"),
    "/static/fonts/ubuntu.ttf": ("fonts/Ubuntu[wdth,wght].ttf", "font/ttf"),
}
CSP = (
    "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; "
    "img-src 'self' data:; font-src 'self'; base-uri 'none'; form-action 'none'; "
    "frame-ancestors 'none'"
)
REFUSAL_STATUS = {
    "unknown_plan": HTTPStatus.NOT_FOUND,
    "no_device": HTTPStatus.NOT_FOUND,
    "plan_expired": HTTPStatus.GONE,
    "unknown_job": HTTPStatus.NOT_FOUND,
    "backups_off": HTTPStatus.NOT_FOUND,
    "releases_off": HTTPStatus.NOT_FOUND,
    "hardware_off": HTTPStatus.NOT_FOUND,
    "not_built": HTTPStatus.NOT_IMPLEMENTED,
    "mcp_off": HTTPStatus.NOT_FOUND,
    "unknown_action": HTTPStatus.NOT_FOUND,
    "not_read_only": HTTPStatus.FORBIDDEN,
    # The reader link (Loop 025): what the owner typed is not usable. Never a 5xx: the Hub itself is fine.
    "not_on_the_home_network": HTTPStatus.BAD_REQUEST,
    "not_an_address": HTTPStatus.BAD_REQUEST,
    "not_a_local_name": HTTPStatus.BAD_REQUEST,
    "bad_pair_text": HTTPStatus.BAD_REQUEST,
    "bad_pin": HTTPStatus.BAD_REQUEST,
    "too_many": HTTPStatus.TOO_MANY_REQUESTS,
}


class HubServer(ThreadingHTTPServer):
    daemon_threads = True
    # SO_REUSEADDR on Windows lets another socket take the same port: never set it there.
    allow_reuse_address = sys.platform != "win32"

    def __init__(
        self,
        port: int,
        source: SimulatedSource,
        ops: OperationsService,
        usb: UsbLister | None = None,
        catalogue: Catalogue | None = None,
        backups: BackupFlow | None = None,
        mydevice: MyDevice | None = None,
        reader_mcp: ReaderMcp | None = None,
    ) -> None:
        self.token = secrets.token_urlsafe(32)
        self.source = source
        self.ops = ops
        # Real ports, read-only, kept apart from the simulated bench: plans never see them.
        self.usb = usb if usb is not None else UsbLister.for_this_computer()
        # Firmware releases: GitHub (read only) and verified copies on this computer. None = off.
        self.catalogue = catalogue
        # The page's backup workflow: simulated readers and a simulated esptool only. None = off.
        self.backups = backups
        # « My device » (Loop 024, D-070): the owner's real reader, on the owner's click. None = off.
        self.mydevice = mydevice
        # « MCP / My device » (Loop 025, D-074): the reader's MCP server over Wi-Fi, read-only. None = off.
        self.reader_mcp = reader_mcp
        super().__init__((HOST, port), HubHandler)

    def server_bind(self) -> None:
        exclusive = getattr(socket, "SO_EXCLUSIVEADDRUSE", None)
        if exclusive is not None:
            self.socket.setsockopt(socket.SOL_SOCKET, exclusive, 1)
        super().server_bind()

    def handle_error(self, request: Any, client_address: Any) -> None:
        # A browser closing an idle keep-alive connection is not an error.
        if isinstance(sys.exc_info()[1], ConnectionError):
            return
        super().handle_error(request, client_address)

    @property
    def port(self) -> int:
        return int(self.server_address[1])

    @property
    def url(self) -> str:
        return f"http://{HOST}:{self.port}/?t={self.token}"

    def allowed_hosts(self) -> set[str]:
        return {f"{HOST}:{self.port}", f"localhost:{self.port}"}

    def allowed_origins(self) -> set[str]:
        return {f"http://{h}" for h in self.allowed_hosts()}


class HubHandler(BaseHTTPRequestHandler):
    server: HubServer
    server_version = f"PocketHub/{__version__}"
    sys_version = ""
    protocol_version = "HTTP/1.1"
    quiet: ClassVar[bool] = False

    # --- plumbing -----------------------------------------------------------

    def log_message(self, format: str, *args: Any) -> None:  # noqa: A002 (stdlib name)
        if self.quiet:
            return
        # Never log the query string: the first request carries the token.
        path = urlsplit(self.path).path
        sys.stderr.write(f"pocket-hub: {self.command} {path} -> {args[1] if len(args) > 1 else ''}\n")

    def _send(self, status: int, body: bytes, ctype: str, extra: dict[str, str] | None = None) -> None:
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Content-Security-Policy", CSP)
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        if self.close_connection:
            self.send_header("Connection", "close")
        for key, value in (extra or {}).items():
            self.send_header(key, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _json(self, status: int, data: Any) -> None:
        self._send(status, json.dumps(data).encode("utf-8"), "application/json; charset=utf-8")

    def _error(self, status: int, code: str, message: str) -> None:
        self._json(status, {"error": code, "message": message})

    def _host_ok(self) -> bool:
        return self.headers.get("Host", "") in self.server.allowed_hosts()

    def _token_ok(self) -> bool:
        token = self.server.token
        auth = self.headers.get("Authorization", "")
        if auth.startswith("Bearer ") and hmac.compare_digest(auth[7:].encode(), token.encode()):
            return True
        try:
            jar = SimpleCookie(self.headers.get("Cookie", ""))
        except CookieError:
            return False
        morsel = jar.get(COOKIE)
        return morsel is not None and hmac.compare_digest(morsel.value.encode(), token.encode())

    def _read_json(self) -> dict[str, Any] | None:
        ctype = self.headers.get("Content-Type", "").split(";")[0].strip().lower()
        if ctype != "application/json":
            self._error(415, "bad_content_type", "Send application/json.")
            return None
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            length = -1
        if length < 0 or length > MAX_BODY:
            self._error(413, "too_large", f"Bodies are at most {MAX_BODY} bytes.")
            return None
        raw = self.rfile.read(length) if length else b"{}"
        try:
            data = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            self._error(400, "bad_json", "The body is not valid JSON.")
            return None
        if not isinstance(data, dict):
            self._error(400, "bad_json", "The body must be a JSON object.")
            return None
        return data

    # --- routes -------------------------------------------------------------

    def do_HEAD(self) -> None:  # noqa: N802 (stdlib name)
        self.do_GET()

    def do_GET(self) -> None:  # noqa: N802 (stdlib name)
        if not self._host_ok():
            self._error(421, "bad_host", "This server answers on 127.0.0.1 only.")
            return
        url = urlsplit(self.path)
        if url.path == "/":
            given = parse_qs(url.query).get("t", [""])[0]
            if given and hmac.compare_digest(given.encode(), self.server.token.encode()):
                cookie = f"{COOKIE}={self.server.token}; HttpOnly; SameSite=Strict; Path=/"
                self._send(303, b"", "text/plain", {"Location": "/", "Set-Cookie": cookie})
                return
            if not self._token_ok():
                # A page, not a bare line: it holds no key and asks for nothing but its own style.
                self._file("401.html", "text/html; charset=utf-8", status=401)
                return
            self._file("index.html", "text/html; charset=utf-8")
            return
        if url.path in STATIC:
            name, ctype = STATIC[url.path]
            self._file(name, ctype)
            return
        if not url.path.startswith("/api/"):
            self._error(404, "not_found", "No such page.")
            return
        if not self._token_ok():
            self._error(401, "unauthorized", "Open the address printed in the terminal.")
            return
        if url.path == "/api/status":
            self._json(200, self._status())
        elif url.path == "/api/devices":
            devices = [d.to_json() for d in self.server.source.devices()]
            self._json(200, {"scenario": self.server.source.scenario, "devices": devices})
        elif url.path == "/api/scenarios":
            self._json(200, {"scenarios": SimulatedSource.scenarios()})
        elif url.path == "/api/usb":
            # Read on demand only: each request reads the registry once, and opens no port.
            self._json(200, self.server.usb.listing())
        elif url.path == "/api/releases":
            # Asks GitHub only when the page asks, and keeps the answer five minutes.
            refresh = parse_qs(url.query).get("refresh", [""])[0] == "1"
            cat = self.server.catalogue
            self._json(200, cat.releases(refresh) if cat else {"state": "off", "releases": []})
        elif url.path == "/api/firmware":
            cat = self.server.catalogue
            self._json(200, {"state": "on" if cat else "off", "releases": cat.local() if cat else []})
        elif url.path == "/api/backups":
            flow = self.server.backups
            self._json(200, flow.listing() if flow else {"simulated": True, "records": [], "state": "off"})
        elif url.path.startswith(("/api/backup/jobs/", "/api/jobs/")):
            try:
                self._json(200, {"job": self._flow().job_json(url.path.rsplit("/", 1)[1])})
            except Refused as err:
                self._error(REFUSAL_STATUS.get(err.code, HTTPStatus.CONFLICT), err.code, err.message)
        elif url.path == "/api/mydevice":
            # Reads Windows's port list once; opens no port and starts nothing.
            md = self.server.mydevice
            self._json(200, md.view() if md else {"state": "off", "real": True, "ports": [], "records": []})
        elif url.path.startswith("/api/mydevice/jobs/"):
            try:
                self._json(200, {"job": self._mine().job_json(url.path.rsplit("/", 1)[1])})
            except Refused as err:
                self._error(REFUSAL_STATUS.get(err.code, HTTPStatus.CONFLICT), err.code, err.message)
        elif url.path == "/api/mcp":
            mcp = self.server.reader_mcp
            self._json(200, mcp.view() if mcp else {"mode": "off"})
        elif url.path == "/api/rules":
            self._json(200, rules())
        elif url.path == "/api/journal":
            entries = self.server.ops.journal.entries()
            self._json(200, {"entries": entries, "chain_ok": self.server.ops.journal.verify(entries)})
        else:
            self._error(404, "not_found", "No such endpoint.")

    def do_POST(self) -> None:  # noqa: N802 (stdlib name)
        # One request per connection: a refused body is never read, so the stream is not reused.
        self.close_connection = True
        if not self._host_ok():
            self._error(421, "bad_host", "This server answers on 127.0.0.1 only.")
            return
        if self.headers.get("Origin", "") not in self.server.allowed_origins():
            self._error(403, "bad_origin", "Requests must come from the Hub's own page.")
            return
        if not self._token_ok():
            self._error(401, "unauthorized", "Open the address printed in the terminal.")
            return
        data = self._read_json()
        if data is None:
            return
        path = urlsplit(self.path).path
        parts = path.strip("/").split("/")
        try:
            if path == "/api/scenario":
                name = data.get("name")
                if not isinstance(name, str):
                    raise Refused("bad_request", "name must be a string.")
                try:
                    self.server.source.set_scenario(name)
                except ValueError as err:
                    raise Refused("bad_request", str(err)) from None
                self._json(200, {"scenario": name})
            elif path == "/api/mydevice/choose":
                port = data.get("port")
                if not isinstance(port, str):
                    raise Refused("bad_request", "port must be a string.")
                self._json(200, self._mine().choose(port))
            elif path == "/api/mydevice/forget":
                self._json(200, self._mine().forget())
            elif path == "/api/mydevice/prepare":
                kind, tag, backup = data.get("kind"), data.get("tag", ""), data.get("backup", "")
                if not all(isinstance(v, str) for v in (kind, tag, backup)):
                    raise Refused("bad_request", "kind, tag and backup must be strings.")
                self._json(200, self._mine().prepare(str(kind), str(tag), str(backup)))
            elif path == "/api/mydevice/writes/open":
                sentence = data.get("sentence")
                if not isinstance(sentence, str):
                    raise Refused("bad_request", "sentence must be a string.")
                self._json(200, self._mine().open_writes(sentence))
            elif path == "/api/mydevice/writes/close":
                self._json(200, self._mine().close_writes())
            elif path == "/api/mydevice/start":
                plan_id, phrase = data.get("plan_id"), data.get("phrase")
                if not isinstance(plan_id, str) or not isinstance(phrase, str):
                    raise Refused("bad_request", "plan_id and phrase must be strings.")
                self._json(202, {"job": self._mine().start(plan_id, phrase).to_json()})
            elif path.startswith("/api/mcp/"):
                self._json(200, self._mcp_post(path[len("/api/mcp/") :], data))
            elif path == "/api/releases/download":
                tag = data.get("tag")
                if not isinstance(tag, str):
                    raise Refused("bad_request", "tag must be a string.")
                if self.server.catalogue is None:
                    raise Refused("releases_off", "The firmware catalogue is off in this Hub.")
                try:
                    self._json(200, {"release": self.server.catalogue.download(tag)})
                except BadRelease as err:
                    raise Refused(err.code, err.message) from None
            elif path == "/api/backup/prepare":
                device_id, outcome = data.get("device_id"), data.get("outcome", "works")
                if not isinstance(device_id, str) or not isinstance(outcome, str):
                    raise Refused("bad_request", "device_id and outcome must be strings.")
                self._json(200, self._flow().prepare(device_id, outcome))
            elif path == "/api/update/prepare":
                fields = {k: data.get(k) for k in ("device_id", "tag", "backup")}
                outcome = data.get("outcome", "works")
                if not all(isinstance(v, str) for v in (*fields.values(), outcome)):
                    raise Refused("bad_request", "device_id, tag, backup and outcome must be strings.")
                self._json(
                    200,
                    self._flow().prepare_update(
                        str(fields["device_id"]), str(fields["tag"]), str(fields["backup"]), str(outcome)
                    ),
                )
            elif path == "/api/rollback/prepare":
                fields = {k: data.get(k) for k in ("device_id", "backup")}
                outcome = data.get("outcome", "works")
                if not all(isinstance(v, str) for v in (*fields.values(), outcome)):
                    raise Refused("bad_request", "device_id, backup and outcome must be strings.")
                self._json(
                    200,
                    self._flow().prepare_rollback(
                        str(fields["device_id"]), str(fields["backup"]), str(outcome)
                    ),
                )
            elif path in {"/api/backup/start", "/api/update/start", "/api/rollback/start"}:
                plan_id, phrase = data.get("plan_id"), data.get("phrase")
                if not isinstance(plan_id, str) or not isinstance(phrase, str):
                    raise Refused("bad_request", "plan_id and phrase must be strings.")
                self._json(202, {"job": self._flow().start(plan_id, phrase).to_json()})
            elif path == "/api/update/check":
                self._json(200, self._update_check(data))
            elif path == "/api/plans":
                request = OperationRequest.from_json(data)
                cat = self.server.catalogue
                if cat is not None and request.kind == "flash_app":
                    # With a catalogue, an app image is one the Hub verified itself, never a typed digest.
                    known = cat.find_image(request.image_sha256)
                    if known is None or known.get("image_bytes") != request.image_size:
                        raise Refused(
                            "image_not_verified",
                            "This image is not a verified release on this computer: "
                            "download or import it first.",
                        )
                plan, expires_at = self.server.ops.plan(request)
                self._json(201, {"plan": plan.to_json(), "expires_at": int(expires_at)})
            elif len(parts) == 4 and parts[:2] == ["api", "plans"] and parts[3] == "confirm":
                phrase = data.get("phrase")
                if not isinstance(phrase, str):
                    raise Refused("bad_request", "phrase must be a string.")
                self.server.ops.confirm(parts[2], phrase)
                self._json(200, {"confirmed": True})
            elif len(parts) == 4 and parts[:2] == ["api", "plans"] and parts[3] == "execute":
                self._json(200, {"result": self.server.ops.execute(parts[2]).to_json()})
            else:
                self._error(404, "not_found", "No such endpoint.")
        except Refused as err:
            self._error(REFUSAL_STATUS.get(err.code, HTTPStatus.CONFLICT), err.code, err.message)

    def do_PUT(self) -> None:  # noqa: N802 (stdlib name)
        self._error(405, "method_not_allowed", "GET and POST only.")

    do_DELETE = do_PUT  # noqa: N815 (stdlib name)
    do_PATCH = do_PUT  # noqa: N815 (stdlib name)

    def _file(self, name: str, ctype: str, status: int = 200) -> None:
        self._send(status, (WEB_DIR / name).read_bytes(), ctype)

    def _flow(self) -> BackupFlow:
        if self.server.backups is None:
            raise Refused("backups_off", "Backups from the page are off in this Hub.")
        return self.server.backups

    def _mcp_post(self, action: str, data: dict[str, Any]) -> dict[str, Any]:
        mcp = self.server.reader_mcp
        if mcp is None:
            raise Refused("mcp_off", "The reader's MCP link is off in this Hub.")

        def text(key: str, default: str = "") -> str:
            value = data.get(key, default)
            if not isinstance(value, str):
                raise Refused("bad_request", f"{key} must be a string.")
            return value

        if action == "mode":
            return mcp.set_mode(text("mode"))
        if action == "configure":
            port = data.get("port", 8765)
            if not isinstance(port, int) or isinstance(port, bool):
                raise Refused("bad_request", "port must be a number.")
            return mcp.configure(text("pair_text"), text("address"), port, text("pin"))
        if action == "lookup":
            return mcp.lookup(text("name", "pocketbrain.local"))
        if action == "pair":
            return mcp.pair(text("code"))
        if action == "poll":
            return mcp.poll()
        if action == "test":
            return mcp.test()
        if action == "tools":
            return mcp.list_tools()
        if action == "call":
            arguments = data.get("arguments", {})
            if not isinstance(arguments, dict):
                raise Refused("bad_request", "arguments must be an object.")
            return {"answer": mcp.call(text("name"), arguments), "view": mcp.view()}
        if action == "forget":
            return mcp.forget()
        if action == "sim/approve":
            return mcp.sim_decide(True)
        if action == "sim/deny":
            return mcp.sim_decide(False)
        if action == "sim/new-code":
            return mcp.sim_new_code()
        raise Refused("unknown_action", "No such MCP action.")

    def _mine(self) -> MyDevice:
        if self.server.mydevice is None:
            raise Refused(
                "hardware_off", "Real actions are off in this Hub: the page offers simulation only."
            )
        return self.server.mydevice

    def _update_check(self, data: dict[str, Any]) -> dict[str, Any]:
        device_id, tag = data.get("device_id"), data.get("tag")
        backup_sha256, backup_taken_at = data.get("backup_sha256", ""), data.get("backup_taken_at", 0)
        if not isinstance(device_id, str) or not isinstance(tag, str) or not isinstance(backup_sha256, str):
            raise Refused("bad_request", "device_id, tag and backup_sha256 must be strings.")
        if isinstance(backup_taken_at, bool) or not isinstance(backup_taken_at, int):
            raise Refused("bad_request", "backup_taken_at must be an integer.")
        cat = self.server.catalogue
        release = next((r for r in cat.local() if r.get("tag") == tag), None) if cat else None
        return prechecks(
            self.server.source.find(device_id),
            release,
            backup_sha256,
            backup_taken_at,
            self.server.ops.clock(),
        )

    def _real_on(self) -> bool:
        return self.server.mydevice is not None and self.server.mydevice.state == "on"

    def _status(self) -> dict[str, Any]:
        return {
            "version": __version__,
            "listening": f"{HOST}:{self.server.port}",
            # « on_request »: the real reader is reached only from « My device », on the owner's click.
            "hardware_actions": "on_request" if self._real_on() else "disabled",
            "my_device": self.server.mydevice.state if self.server.mydevice else "off",
            "reader_mcp": self.server.reader_mcp.mode if self.server.reader_mcp else "off",
            "device_source": "simulated",
            "scenario": self.server.source.scenario,
            "device_count": len(self.server.source.devices()),
            "usb_listing": self.server.usb.state,
            "backup": "off" if self.server.backups is None else "simulated",
            "update": "simulated"
            if self.server.backups is not None and self.server.backups.catalogue is not None
            else "off",
            "rollback": "off" if self.server.backups is None else "simulated",
            "releases": "off"
            if self.server.catalogue is None
            else ("github" if self.server.catalogue.online else "local-only"),
        }
