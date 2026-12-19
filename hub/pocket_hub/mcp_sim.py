"""A simulated reader for « MCP / My device »: the reader's contract, answered in memory (Loop 025).

It keeps the contract of lib/pb_mcp (http.cpp, server.cpp, pairing.cpp, the tool files) as far as
the Hub uses it: ``GET /.well-known/pocket-brain``, ``POST /pair`` with an 8-character code, a pending
request the owner approves or denies « on the reader » (here: buttons in the page), ``GET /pair/<id>``
giving the token once, then ``POST /mcp`` with ``initialize``, ``tools/list`` (only the tools the
token's scopes allow) and ``tools/call`` on made-up notes. Nothing leaves this computer; every answer
says « simulated ».

The real reader may differ where this file guesses: what it is shown here is written in
docs/contracts/hub-reader.md, for agent B to confirm.
"""

from __future__ import annotations

import json
import secrets
from typing import Any

ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
VERSION = "0.7.0"
INSTRUCTIONS = (
    "Simulated Pocket Brain reader. This server stops by itself after 15 minutes without an "
    "authenticated request; the owner sets that time on the reader."
)
NOTES = {
    "Projects/pocket-brain.md": "# Pocket Brain\n\nA made-up note of the simulated reader: the project card.",
    "Areas/reading.md": "# Reading\n\nMade-up: three books in progress.",
    "Inbox/idea.md": "# Idea\n\nMade-up: try the portal from the phone.",
}
TOOLS: tuple[tuple[Any, ...], ...] = (
    ("pb_memory_search", "Search notes", "read", True, {"query": "string", "limit": "integer"}, ["query"]),
    ("pb_read_note", "Read a note", "read", True, {"path": "string"}, ["path"]),
    ("pb_list_notes", "List notes", "read", True, {"folder": "string", "limit": "integer"}, []),
    ("pb_list_places", "List PARA places", "read", True, {}, []),
    ("pb_capture_note", "Capture a note", "write", False, {"text": "string"}, ["text"]),
    ("pb_habit_summary", "Habit summary", "habits", True, {}, []),
)


class SimulatedReader:
    """The transport reader_mcp.py uses in simulation: same requests, answered here."""

    simulated = True

    def __init__(self) -> None:
        self.code = "".join(secrets.choice(ALPHABET) for _ in range(8))
        self.pairing: dict[str, Any] | None = None
        self.tokens: dict[str, dict[str, Any]] = {}  # token -> record, as the reader keeps hashes
        self.on = True  # False: the reader's server stopped (idle stop, or Pocket Brain closed)

    # --- what the owner does on the reader ----------------------------------------------------

    def decide(self, approve: bool) -> bool:
        if not self.pairing or self.pairing["status"] != "pending":
            return False
        self.pairing["status"] = "approved" if approve else "denied"
        if approve:
            token = "pbt_sim_" + secrets.token_urlsafe(24)
            self.pairing["token"] = token
            self.tokens[token] = {"id": "tok_" + secrets.token_hex(4), "scopes": self.pairing["scopes"]}
        return True

    def revoke_all(self) -> None:
        self.tokens.clear()

    def new_code(self) -> str:
        self.code = "".join(secrets.choice(ALPHABET) for _ in range(8))
        self.pairing = None
        return self.code

    # --- what the Hub sends -------------------------------------------------------------------

    def request(
        self, method: str, path: str, body: dict[str, Any] | None = None, token: str | None = None
    ) -> tuple[int, dict[str, Any]]:
        from .mcp_link import LinkError

        if not self.on:
            raise LinkError("unreachable", "No answer from the simulated reader: its server is stopped.")
        if method == "GET" and path == "/.well-known/pocket-brain":
            return 200, {
                "name": "Pocket Brain (simulated)",
                "mcp_endpoint": "/mcp",
                "pair_endpoint": "/pair",
                "auth": "bearer token from device-confirmed pairing",
                "pairing_open": self.pairing is None or self.pairing["status"] == "pending",
                "scheme": "https",
            }
        if method == "POST" and path == "/pair":
            return self._pair(body or {})
        if method == "GET" and path.startswith("/pair/"):
            return self._poll(path[6:])
        if method == "POST" and path == "/mcp":
            return self._mcp(body or {}, token)
        return 404, {"error": "not_found"}

    def _pair(self, body: dict[str, Any]) -> tuple[int, dict[str, Any]]:
        if self.pairing and self.pairing["status"] == "pending":
            return 409, {"error": "pairing_refused", "message": "A request is already waiting on the device."}
        if str(body.get("code", "")).upper() != self.code:
            return 403, {"error": "pairing_refused", "message": "Wrong code."}
        scopes = [s for s in body.get("scopes", ["read"]) if s in {"read", "write", "habits"}] or ["read"]
        self.pairing = {"id": "pr_" + secrets.token_hex(6), "status": "pending", "scopes": scopes}
        return 202, {
            "status": "pending",
            "request_id": self.pairing["id"],
            "poll": f"/pair/{self.pairing['id']}",
        }

    def _poll(self, request_id: str) -> tuple[int, dict[str, Any]]:
        if not self.pairing or self.pairing["id"] != request_id:
            return 404, {"error": "unknown_request"}
        status = self.pairing["status"]
        if status == "pending":
            return 200, {"status": "pending"}
        if status == "denied":
            return 403, {"status": "denied"}
        if status == "approved" and "token" in self.pairing:
            token = self.pairing.pop("token")  # given once
            self.pairing["status"] = "collected"
            record = self.tokens[token]
            return 200, {
                "status": "approved",
                "token": token,
                "token_id": record["id"],
                "scopes": ",".join(record["scopes"]),
                "message": "Store this token now: it is shown only once.",
            }
        return 410, {"status": "expired"}

    def _mcp(self, body: dict[str, Any], token: str | None) -> tuple[int, dict[str, Any]]:
        record = self.tokens.get(token or "")
        if record is None:
            return 401, {"error": "unauthorized"}
        rpc_id = body.get("id")
        method = body.get("method")
        if method == "initialize":
            result: dict[str, Any] = {
                "protocolVersion": "2025-11-25",
                "capabilities": {"tools": {}},
                "serverInfo": {"name": "pocket-brain (simulated)", "version": VERSION},
                "instructions": INSTRUCTIONS,
            }
        elif method == "tools/list":
            result = {"tools": [self._tool(t) for t in TOOLS if t[2] in record["scopes"]]}
        elif method == "tools/call":
            result = self._call(body.get("params") or {}, record)
        else:
            return 200, {
                "jsonrpc": "2.0",
                "id": rpc_id,
                "error": {"code": -32601, "message": "method not found"},
            }
        return 200, {"jsonrpc": "2.0", "id": rpc_id, "result": result}

    @staticmethod
    def _tool(tool: tuple[Any, ...]) -> dict[str, Any]:
        name, title, _scope, read_only, props, required = tool
        return {
            "name": name,
            "title": title,
            "description": f"{title} (simulated reader).",
            "inputSchema": {
                "type": "object",
                "properties": {k: {"type": v} for k, v in props.items()},
                "required": required,
                "additionalProperties": False,
            },
            "annotations": {"readOnlyHint": read_only, "destructiveHint": False},
        }

    @staticmethod
    def _call(params: dict[str, Any], record: dict[str, Any]) -> dict[str, Any]:
        name = params.get("name")
        args = params.get("arguments") or {}
        scope = next((t[2] for t in TOOLS if t[0] == name), None)
        if scope is None or scope not in record["scopes"]:
            return {
                "isError": True,
                "content": [{"type": "text", "text": "this tool needs another permission"}],
            }
        if name == "pb_list_places":
            text = "Inbox\nProjects\nAreas\nResources\nArchives"
        elif name == "pb_list_notes":
            folder = str(args.get("folder", ""))
            text = "\n".join(p for p in NOTES if p.startswith(folder)) or "No note."
        elif name == "pb_read_note":
            text = NOTES.get(str(args.get("path", "")), "")
            if not text:
                return {"isError": True, "content": [{"type": "text", "text": "no such note"}]}
        else:
            words = str(args.get("query", "")).lower().split()
            hits = [p for p, body in NOTES.items() if any(w in body.lower() for w in words)]
            text = (
                "\n".join(f"- {p}: {json.dumps(NOTES[p].splitlines()[-1])}" for p in hits)
                or "No note matches."
            )
        return {"content": [{"type": "text", "text": text}]}
