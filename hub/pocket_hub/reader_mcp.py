"""« MCP / My device »: the reader's MCP server over the home Wi-Fi, read-only (Loop 025, D-074).

Two modes, never mixed:

- **simulated** (the default): a reader answered in memory (mcp_sim.py), with the real contract. The
  token it gives is kept in memory only and forgotten when the Hub stops.
- **real**: the owner's X4 Pro at a private address of the home network, through mcp_link.py (pinned
  HTTPS). The token the reader gives after the owner approved on its screen is kept with
  secret_store.py (DPAPI on Windows) under ``reader-mcp-token``, apart from any AI key.

What the page can do: set the reader's address (paste the pairing text or type address, port and pin),
look up ``pocketbrain.local``, pair with the code shown on the reader (scopes ``read`` only), follow the
pairing, test the connection, list the tools, call a **read** tool with its arguments, and forget the
token. A tool outside ``READ_TOOLS`` is refused here, before any request.

What the page never receives: the token, in any form. It sees whether one is kept, its id on the
reader (to revoke it there) and its scopes. The journal records events, never the token or the
answers' text.
"""

from __future__ import annotations

import json
import threading
import time
from collections.abc import Callable
from pathlib import Path
from typing import Any, Protocol

from . import __version__
from .mcp_link import (
    DEFAULT_PORT,
    LinkError,
    PinnedHttps,
    Target,
    parse_pair_text,
    parse_pin,
    private_address,
    resolve_local,
)
from .mcp_sim import SimulatedReader
from .operations import Journal, Refused
from .secret_store import READER_MCP_TOKEN, SecretStore

CLIENT_NAME = "Pocket Hub (read-only)"
SCOPES = ["read"]  # read-only first (owner's directive of 2026-12-18); the reader may only lower them
# The read-scope tools of lib/pb_mcp, with the arguments the Hub lets the owner fill in.
READ_TOOLS: dict[str, dict[str, str]] = {
    "pb_memory_search": {"query": "string", "limit": "integer"},
    "pb_read_note": {"path": "string"},
    "pb_list_notes": {"folder": "string", "limit": "integer"},
    "pb_list_places": {},
}
MAX_TEXT = 8000  # the answer shown in the page is cut there
PAIRING_GIVE_UP_S = 125  # the reader's 120 s window, plus one poll
POLL_EVERY_S = 3  # one handshake costs the reader about 45 KB of its RAM while it lasts
CONFIG_FILE = "reader-mcp.json"


class Transport(Protocol):
    def request(
        self, method: str, path: str, body: dict[str, Any] | None = None, token: str | None = None
    ) -> tuple[int, dict[str, Any]]: ...


class ReaderMcp:
    def __init__(
        self,
        data_dir: Path,
        store: SecretStore | None = None,
        clock: Callable[[], float] = time.time,
        allow_loopback: bool = False,  # tests only: a local HTTPS server stands in for the reader
    ) -> None:
        self.data_dir = data_dir
        self.store = store or SecretStore(data_dir)
        self.clock = clock
        self.allow_loopback = allow_loopback
        self.journal = Journal()
        self.sim = SimulatedReader()
        self._sim_token: str | None = None
        self.sim_info: dict[str, Any] = {}
        self._lock = threading.Lock()
        self.mode = "simulated"
        self.target: Target | None = None
        self.token_info: dict[str, Any] = {}
        self.pairing: dict[str, Any] | None = None
        self.status: dict[str, Any] = {}
        self.tools: list[dict[str, Any]] = []
        self.busy = False
        self._load()

    # --- configuration --------------------------------------------------------------------------

    def _config_path(self) -> Path:
        return self.data_dir / CONFIG_FILE

    def _load(self) -> None:
        path = self._config_path()
        try:
            data = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
        except (OSError, ValueError):
            data = {}
        target = data.get("target")
        if isinstance(target, dict):
            try:
                self.target = Target(
                    str(target["host"]),
                    private_address(str(target["address"]), self.allow_loopback),
                    int(target["port"]),
                    parse_pin(str(target["pin"])),
                )
            except (KeyError, ValueError, LinkError):
                self.target = None
        info = data.get("token")
        self.token_info = info if isinstance(info, dict) and self.store.has(READER_MCP_TOKEN) else {}

    def _save(self) -> None:
        data = {"target": self.target.to_json() if self.target else None, "token": self.token_info or None}
        self.data_dir.mkdir(parents=True, exist_ok=True)
        self._config_path().write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")

    def set_mode(self, mode: str) -> dict[str, Any]:
        if mode not in {"simulated", "real"}:
            raise Refused("bad_request", "The mode is simulated or real.")
        if mode != self.mode:
            self.mode = mode
            self.pairing = None
            self.status = {}
            self.tools = []
            self._note("mode", mode)
        return self.view()

    def configure(
        self, pair_text: str = "", address: str = "", port: int = DEFAULT_PORT, pin: str = ""
    ) -> dict[str, Any]:
        """The reader's address and pin, from the pairing text or typed. Real mode only."""
        self._need("real")
        try:
            if pair_text:
                parsed = parse_pair_text(pair_text, self.allow_loopback)
                found = parsed["address"] or resolve_local(parsed["host"], parsed["port"])
                target = Target(
                    parsed["host"], private_address(found, self.allow_loopback), parsed["port"], parsed["pin"]
                )
                code = parsed["code"]
            else:
                target = Target(
                    "pocketbrain.local",
                    private_address(address, self.allow_loopback),
                    int(port),
                    parse_pin(pin),
                )
                code = ""
        except LinkError as err:
            raise Refused(err.code, err.message) from None
        if not 1 <= target.port <= 65535:
            raise Refused("bad_request", "The port is 1 to 65535.")
        changed = self.target is None or self.target.pin != target.pin
        self.target = target
        if changed and self.token_info:
            # Another reader (another key): the kept token belongs to the old one.
            self.store.forget(READER_MCP_TOKEN)
            self._note("token_forgotten", "the reader's key changed")
            self.token_info = {}
        self.status = {}
        self.tools = []
        self._save()
        self._note("configured", f"{target.address}:{target.port}")
        view = self.view()
        view["code"] = code  # from the pasted text, so the page can fill the pairing field
        return view

    def lookup(self, name: str = "pocketbrain.local") -> dict[str, Any]:
        self._need("real")
        try:
            address = resolve_local(name)
        except LinkError as err:
            raise Refused(err.code, err.message) from None
        self._note("looked_up", f"{name} -> {address}")
        return {"name": name, "address": address}

    # --- pairing ----------------------------------------------------------------------------------

    def pair(self, code: str) -> dict[str, Any]:
        code = code.strip().upper()
        status, answer = self._send(
            "POST", "/pair", {"code": code, "client_name": CLIENT_NAME, "scopes": SCOPES}
        )
        if status != 202:
            self._note("pair_refused", str(answer.get("message", status)))
            raise Refused("pairing_refused", str(answer.get("message") or "The reader refused the pairing."))
        request_id = str(answer.get("request_id", ""))
        self.pairing = {"id": request_id, "status": "pending", "started_at": int(self.clock())}
        self._note("pair_requested", "waiting for the owner on the reader")
        return self.view()

    def poll(self) -> dict[str, Any]:
        if not self.pairing:
            raise Refused("no_pairing", "No pairing is waiting.")
        # The reader keeps a request only until its 120 s pairing window ends (reader-mcp/1, agent B):
        # past that, asking again costs the reader a handshake for nothing.
        if self.clock() - float(self.pairing.get("started_at", 0)) > PAIRING_GIVE_UP_S:
            self.pairing = None
            self._note("pair_expired", "gave up after the reader's pairing window")
            raise Refused("pairing_expired", "The code expired. On the reader, open Pair agent again.")
        status, answer = self._send("GET", f"/pair/{self.pairing['id']}")
        state = str(answer.get("status", ""))
        if status == 200 and state == "approved" and isinstance(answer.get("token"), str):
            token = answer["token"]
            info = {
                "id": str(answer.get("token_id", "")),
                "scopes": [s for s in str(answer.get("scopes", "")).split(",") if s],
                "since": int(self.clock()),
            }
            if self.mode == "real":
                self.store.set(READER_MCP_TOKEN, token)
                self.token_info = info
                self._save()
            else:
                self._sim_token = token
                self.sim_info = info
            del token, answer
            self.pairing = None
            scopes = ",".join(str(x) for x in info["scopes"]) if isinstance(info["scopes"], list) else ""
            self._note("paired", f"token {info['id']}, scopes {scopes}")
        elif state == "pending" and status == 200:
            pass
        else:
            ended = {403: "denied", 410: "expired", 404: "expired"}.get(status, "ended")
            self.pairing = None
            self._note("pair_" + ended, "")
            raise Refused(
                f"pairing_{ended}",
                {
                    "denied": "The pairing was refused on the reader.",
                    "expired": "The pairing took too long (2 minutes). Ask the reader for a new code.",
                }.get(ended, "The reader ended the pairing."),
            )
        return self.view()

    def forget(self) -> dict[str, Any]:
        """Forget the token here. Revoking it on the reader is the owner's, from the reader's menu."""
        info = self._info()
        if self.mode == "real":
            self.store.forget(READER_MCP_TOKEN)
            self.token_info = {}
            self._save()
        else:
            self._sim_token = None
            self.sim_info = {}
        self.status, self.tools = {}, []
        self._note("token_forgotten", f"token {info.get('id', '?')}: revoke it on the reader too")
        view = self.view()
        view["revoke_on_reader"] = info.get("id", "")
        return view

    # --- status, tools, read calls ----------------------------------------------------------------

    def test(self) -> dict[str, Any]:
        """Is the reader there, does it know this Hub, what does it say about itself."""
        status: dict[str, Any] = {"checked_at": int(self.clock()), "reachable": False, "auth": "unknown"}
        try:
            code, found = self._send("GET", "/.well-known/pocket-brain")
            status["reachable"] = code == 200
            status["name"] = str(found.get("name", ""))[:80]
            if self._token():
                answer = self._rpc(
                    "initialize",
                    {
                        "protocolVersion": "2025-11-25",
                        "capabilities": {},
                        "clientInfo": {"name": CLIENT_NAME, "version": __version__},
                    },
                )
                info = answer.get("serverInfo", {}) if isinstance(answer.get("serverInfo"), dict) else {}
                status["auth"] = "accepted"
                status["server"] = f"{info.get('name', '?')} {info.get('version', '?')}"[:80]
                status["instructions"] = str(answer.get("instructions", ""))[:600]
            else:
                status["auth"] = "not_paired"
        except Refused as err:
            status["auth"] = "refused" if err.code == "token_refused" else status["auth"]
            status["error"] = err.code
            status["message"] = err.message
        self.status = status
        self._note("tested", f"reachable {status['reachable']}, auth {status['auth']}")
        return self.view()

    def list_tools(self) -> dict[str, Any]:
        answer = self._rpc("tools/list", {})
        tools = []
        for tool in answer.get("tools", []) if isinstance(answer.get("tools"), list) else []:
            if not isinstance(tool, dict):
                continue
            name = str(tool.get("name", ""))
            props = (tool.get("inputSchema") or {}).get("properties") or {}
            hints = tool.get("annotations") or {}
            tools.append(
                {
                    "name": name[:64],
                    "title": str(tool.get("title", ""))[:120],
                    "description": str(tool.get("description", ""))[:400],
                    "read_only": bool(hints.get("readOnlyHint")),
                    # Agent B's contract (reader-mcp/1, hub_first_version): the name in the Hub's list AND
                    # readOnlyHint in the reader's own answer.
                    "callable": name in READ_TOOLS and hints.get("readOnlyHint") is True,
                    "arguments": [
                        {"name": k[:40], "type": str((v or {}).get("type", "string"))[:16]}
                        for k, v in props.items()
                        if isinstance(v, dict) and k in READ_TOOLS.get(name, {})
                    ],
                }
            )
        self.tools = tools
        self._note("tools_listed", f"{len(tools)} tools")
        return self.view()

    def call(self, name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        allowed = READ_TOOLS.get(name)
        if allowed is None:
            self._note("refused", f"{name}: not a read tool")
            raise Refused("not_read_only", "The Hub calls the reader's read-only tools only.")
        listed = next((t for t in self.tools if t["name"] == name), None)
        if listed is not None and not listed["read_only"]:
            self._note("refused", f"{name}: the reader does not mark it read-only")
            raise Refused(
                "not_read_only", "The reader does not mark this tool read-only: the Hub does not call it."
            )
        clean: dict[str, Any] = {}
        for key, value in arguments.items():
            kind = allowed.get(key)
            if kind is None:
                raise Refused("bad_request", f"{name} takes no argument {key!r}.")
            if value in ("", None):
                continue
            if kind == "integer":
                try:
                    clean[key] = int(value)
                except (TypeError, ValueError):
                    raise Refused("bad_request", f"{key} is a whole number.") from None
            else:
                clean[key] = str(value)[:500]
        answer = self._rpc("tools/call", {"name": name, "arguments": clean})
        content = answer.get("content")
        parts: list[Any] = content if isinstance(content, list) else []
        text = "\n".join(
            str(p.get("text", "")) for p in parts if isinstance(p, dict) and p.get("type") == "text"
        )
        self._note("called", f"{name} ({'error' if answer.get('isError') else 'ok'})")
        return {
            "tool": name,
            "real": self.mode == "real",
            "simulated": self.mode == "simulated",
            "error": bool(answer.get("isError")),
            "text": text[:MAX_TEXT],
            "cut": len(text) > MAX_TEXT,
        }

    # --- the simulated reader's own controls (the page plays the owner at the reader) --------------

    def sim_decide(self, approve: bool) -> dict[str, Any]:
        self._need("simulated")
        if not self.sim.decide(approve):
            raise Refused("no_pairing", "No pairing is waiting on the simulated reader.")
        return self.view()

    def sim_new_code(self) -> dict[str, Any]:
        self._need("simulated")
        self.sim.new_code()
        self.pairing = None
        return self.view()

    # --- the view ---------------------------------------------------------------------------------

    def view(self) -> dict[str, Any]:
        info = self._info()
        return {
            "mode": self.mode,
            "real": self.mode == "real",
            "simulated": self.mode == "simulated",
            "target": self.target.to_json() if self.target and self.mode == "real" else None,
            "paired": bool(self._token_present()),
            "token": {"id": info.get("id", ""), "scopes": info.get("scopes", []), "since": info.get("since")}
            if self._token_present()
            else None,
            "protection": self.store.protection if self.mode == "real" else "memory-only (simulated)",
            "pairing": dict(self.pairing) if self.pairing else None,
            # Said by the Hub's own clock, so the page shows a countdown without trusting the browser's.
            "pairing_seconds_left": max(
                0, int(PAIRING_GIVE_UP_S - (self.clock() - float(self.pairing.get("started_at", 0))))
            )
            if self.pairing
            else 0,
            "sim_code": self.sim.code if self.mode == "simulated" else None,
            "sim_waiting": bool(
                self.mode == "simulated" and self.sim.pairing and self.sim.pairing["status"] == "pending"
            ),
            "status": dict(self.status),
            "tools": list(self.tools),
            "read_tools": sorted(READ_TOOLS),
            "scopes_asked": SCOPES,
            "poll_every_s": POLL_EVERY_S,
            "pairing_window_s": PAIRING_GIVE_UP_S,
            "journal": self.journal.entries()[-12:],
            "chain_ok": self.journal.verify(self.journal.entries()),
        }

    # --- inside -------------------------------------------------------------------------------------

    def _need(self, mode: str) -> None:
        if self.mode != mode:
            raise Refused("wrong_mode", f"This works in {mode} mode only.")

    def _info(self) -> dict[str, Any]:
        return dict(self.token_info) if self.mode == "real" else dict(self.sim_info)

    def _token_present(self) -> bool:
        return (
            self.store.has(READER_MCP_TOKEN) and bool(self.token_info)
            if self.mode == "real"
            else bool(self._sim_token)
        )

    def _token(self) -> str | None:
        if self.mode == "simulated":
            return self._sim_token
        return self.store.get(READER_MCP_TOKEN) if self.token_info else None

    def _transport(self) -> Transport:
        if self.mode == "simulated":
            return self.sim
        if self.target is None:
            raise Refused("no_reader", "Give the reader's address first: paste the pairing text or type it.")
        return PinnedHttps(self.target, self.allow_loopback)

    def _send(
        self, method: str, path: str, body: dict[str, Any] | None = None, auth: bool = False
    ) -> tuple[int, dict[str, Any]]:
        with self._lock:
            self.busy = True
        try:
            return self._transport().request(method, path, body, self._token() if auth else None)
        except LinkError as err:
            raise Refused(err.code, err.message) from None
        finally:
            with self._lock:
                self.busy = False

    def _rpc(self, method: str, params: dict[str, Any]) -> dict[str, Any]:
        if not self._token():
            raise Refused("not_paired", "Pair with the reader first.")
        status, answer = self._send(
            "POST", "/mcp", {"jsonrpc": "2.0", "id": 1, "method": method, "params": params}, auth=True
        )
        if status in (401, 403):
            self._note("token_refused", "the reader no longer accepts this Hub's token")
            raise Refused(
                "token_refused", "The reader refused this Hub's token: it may have been revoked. Pair again."
            )
        if status == 429:
            raise Refused("too_many", "The reader asks to wait after failed attempts. Try again in a minute.")
        if status != 200 or "error" in answer:
            message = (
                (answer.get("error") or {}).get("message", "")
                if isinstance(answer.get("error"), dict)
                else ""
            )
            raise Refused("reader_error", f"The reader answered with an error ({status}) {message}".strip())
        result = answer.get("result")
        return result if isinstance(result, dict) else {}

    def _note(self, event: str, detail: str) -> None:
        self.journal.append(self.clock(), event, "", self.mode, detail[:200])
