"""The Hub's only way to the reader over Wi-Fi: HTTPS on the home network, pinned (D-074, proposed).

The reader (lib/pb_mcp, docs/security-tls-secrets.md) serves MCP and pairing on HTTPS, port 8765,
with a self-signed certificate. Its pin, the SHA-256 of the certificate's public key
(SubjectPublicKeyInfo, base64), travels from the reader's screen to the owner, never over the network.
This module:

- **reaches private addresses only**: 10/8, 172.16/12, 192.168/16, 169.254/16 (IPv4), or a name ending in
  ``.local`` that resolves to one of them. Anything else is refused before a connection is made. There
  is no USB path;
- **checks the pin before sending a byte**: the TLS handshake is done without a certificate authority,
  then the reader's certificate is hashed; a different key closes the connection and nothing is sent;
- **knows four requests**: ``GET /.well-known/pocket-brain``, ``POST /pair``, ``GET /pair/<id>`` and
  ``POST /mcp``, with small size limits on answers.

It never logs, prints or returns the bearer token it is given; reader_mcp.py decides when to send it.
"""

from __future__ import annotations

import base64
import hashlib
import hmac
import http.client
import ipaddress
import json
import re
import socket
import ssl
import urllib.parse
from dataclasses import dataclass
from typing import Any

DEFAULT_PORT = 8765
TIMEOUT_S = 10.0
MAX_ANSWER = 256 * 1024
PROTOCOL_VERSION = "2025-11-25"  # the reader accepts it with plain initialize (lib/pb_mcp/server.hpp)
PATHS = ("/.well-known/pocket-brain", "/pair", "/mcp")
_CODE = re.compile(r"^[A-Z2-7]{8}$")
_REQUEST_ID = re.compile(r"^[A-Za-z0-9_-]{1,64}$")
# 10/8, 172.16/12, 192.168/16, 169.254/16, written as numbers so no text here looks like a wildcard address.
_NETWORKS = tuple(
    ipaddress.IPv4Network((ipaddress.IPv4Address(first), prefix))
    for first, prefix in ((0x0A000000, 8), (0xAC100000, 12), (0xC0A80000, 16), (0xA9FE0000, 16))
)


class LinkError(Exception):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code
        self.message = message


@dataclass(frozen=True)
class Target:
    """Where the reader is: the name it answers to, the address to dial, its port and its pin."""

    host: str  # the name in the Host header, e.g. pocketbrain.local
    address: str  # the private IPv4 address actually dialled
    port: int
    pin: bytes  # 32 bytes: SHA-256 of the certificate's SubjectPublicKeyInfo

    def to_json(self) -> dict[str, Any]:
        return {"host": self.host, "address": self.address, "port": self.port, "pin": pin_text(self.pin)}


def pin_text(pin: bytes) -> str:
    return "sha256//" + base64.b64encode(pin).decode("ascii")


def parse_pin(text: str) -> bytes:
    raw = text.strip()
    raw = raw[len("sha256//") :] if raw.startswith("sha256//") else raw
    raw = raw.replace("-", "+").replace("_", "/")
    raw += "=" * (-len(raw) % 4)
    try:
        pin = base64.b64decode(raw, validate=True)
    except ValueError:
        pin = b""
    if len(pin) != 32:
        raise LinkError("bad_pin", "The pin is the SHA-256 the reader shows (44 characters of base64).")
    return pin


def private_address(text: str, allow_loopback: bool = False) -> str:
    """The address itself if it is a private IPv4 address of the home network; refused otherwise."""
    try:
        ip = ipaddress.ip_address(text.strip())
    except ValueError:
        raise LinkError("not_an_address", "Give an IPv4 address such as 192.168.1.42.") from None
    if ip.version == 4 and (any(ip in n for n in _NETWORKS) or (allow_loopback and ip.is_loopback)):
        return str(ip)
    raise LinkError(
        "not_on_the_home_network",
        "The Hub reaches the reader only on the home network (10.x, 172.16-31.x, 192.168.x, 169.254.x).",
    )


def resolve_local(name: str, port: int = DEFAULT_PORT) -> str:
    """Looks up a ``.local`` name (mDNS, done by the system) and keeps the first private address."""
    name = name.strip().rstrip(".").lower()
    if not re.fullmatch(r"[a-z0-9-]{1,63}\.local", name):
        raise LinkError(
            "not_a_local_name", "Only a name ending in .local is looked up, such as pocketbrain.local."
        )
    try:
        found = socket.getaddrinfo(name, port, socket.AF_INET, socket.SOCK_STREAM)
    except OSError:
        raise LinkError(
            "not_found", f"{name} did not answer on this network. Is Pocket Brain open on the reader?"
        ) from None
    for *_, sockaddr in found:
        try:
            return private_address(str(sockaddr[0]))
        except LinkError:
            continue
    raise LinkError("not_on_the_home_network", f"{name} resolves outside the home network: refused.")


def parse_pair_text(text: str, allow_loopback: bool = False) -> dict[str, Any]:
    """The text of the reader's pairing QR code: pocketbrain://pair?host=…&port=…&code=…&pin=…[&ip=…]."""
    parsed = urllib.parse.urlparse(text.strip())
    if parsed.scheme != "pocketbrain" or parsed.netloc != "pair":
        raise LinkError(
            "bad_pair_text", "Paste the text under the pairing QR code; it starts with pocketbrain://pair."
        )
    query = {k: v[0] for k, v in urllib.parse.parse_qs(parsed.query).items()}
    for key in ("host", "port", "code", "pin"):
        if not query.get(key):
            raise LinkError("bad_pair_text", f"The pairing text has no {key}.")
    host = query["host"].strip().lower()
    if not re.fullmatch(r"[a-z0-9-]{1,63}\.local", host):
        raise LinkError("bad_pair_text", "The reader's name must end in .local.")
    try:
        port = int(query["port"])
    except ValueError:
        port = 0
    if not 1 <= port <= 65535:
        raise LinkError("bad_pair_text", "The port in the pairing text is not a port.")
    code = query["code"].strip().upper()
    if not _CODE.fullmatch(code):
        raise LinkError("bad_pair_text", "The pairing code is 8 letters and digits.")
    return {
        "host": host,
        "port": port,
        "code": code,
        "pin": parse_pin(query["pin"]),
        "address": private_address(query["ip"], allow_loopback) if query.get("ip") else "",
    }


# --- the certificate's public key, from its DER bytes (no library needed) --------------------------


def _tlv(data: bytes, at: int) -> tuple[int, int, int]:
    """(tag, start of the value, end of the value) of the DER element at `at`."""
    if at + 2 > len(data):
        raise LinkError("bad_certificate", "The reader's certificate is cut short.")
    tag, length = data[at], data[at + 1]
    at += 2
    if length & 0x80:
        count = length & 0x7F
        if count == 0 or count > 4 or at + count > len(data):
            raise LinkError("bad_certificate", "The reader's certificate is not DER.")
        length = int.from_bytes(data[at : at + count], "big")
        at += count
    if at + length > len(data):
        raise LinkError("bad_certificate", "The reader's certificate is cut short.")
    return tag, at, at + length


def spki_sha256(der: bytes) -> bytes:
    """SHA-256 of the SubjectPublicKeyInfo: what ``curl --pinnedpubkey`` and the reader's pin hash."""
    tag, start, _ = _tlv(der, 0)  # Certificate
    if tag != 0x30:
        raise LinkError("bad_certificate", "The reader's certificate is not DER.")
    tag, at, tbs_end = _tlv(der, start)  # TBSCertificate
    if tag != 0x30:
        raise LinkError("bad_certificate", "The reader's certificate is not DER.")
    fields: list[tuple[int, int, int]] = []
    while at < tbs_end and len(fields) < 7:
        tag, value, end = _tlv(der, at)
        fields.append((tag, at, end))
        at = end
    if fields and fields[0][0] == 0xA0:  # [0] version
        fields = fields[1:]
    # serial, signature, issuer, validity, subject, subjectPublicKeyInfo
    if len(fields) < 6 or fields[5][0] != 0x30:
        raise LinkError("bad_certificate", "The reader's certificate has no public key where expected.")
    _, begin, end = fields[5]
    return hashlib.sha256(der[begin:end]).digest()


# --- the connection ---------------------------------------------------------------------------------


class PinnedHttps:
    """One request per connection, to a private address, after the pin matched."""

    def __init__(self, target: Target, allow_loopback: bool = False) -> None:
        private_address(target.address, allow_loopback)
        self.target = target

    def request(
        self, method: str, path: str, body: dict[str, Any] | None = None, token: str | None = None
    ) -> tuple[int, dict[str, Any]]:
        if not (path in PATHS or (path.startswith("/pair/") and _REQUEST_ID.fullmatch(path[6:]))):
            raise LinkError("bad_path", "The Hub asks the reader for four things only.")
        if (method, path) not in {("GET", PATHS[0]), ("POST", "/pair"), ("POST", "/mcp")} and not (
            method == "GET" and path.startswith("/pair/")
        ):
            raise LinkError("bad_path", "The Hub asks the reader for four things only.")
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE  # no authority signs the reader's key: the pin replaces it
        conn = http.client.HTTPSConnection(
            self.target.address, self.target.port, timeout=TIMEOUT_S, context=context
        )
        try:
            try:
                conn.connect()
            except (OSError, ssl.SSLError):
                raise LinkError(
                    "unreachable",
                    f"No answer from {self.target.address}:{self.target.port}. "
                    "Is Pocket Brain open on the reader?",
                ) from None
            sock = conn.sock
            der = sock.getpeercert(binary_form=True) if isinstance(sock, ssl.SSLSocket) else None
            if not der or not hmac.compare_digest(spki_sha256(der), self.target.pin):
                raise LinkError(
                    "wrong_pin",
                    "The device at this address is not the reader you paired with (its key does not match "
                    "the pin). Nothing was sent.",
                )
            headers = {"Host": f"{self.target.host}:{self.target.port}", "Accept": "application/json"}
            payload = None
            if body is not None:
                payload = json.dumps(body).encode("utf-8")
                headers["Content-Type"] = "application/json"
            if path == "/mcp":
                headers["MCP-Protocol-Version"] = PROTOCOL_VERSION
            if token:
                headers["Authorization"] = f"Bearer {token}"
            try:
                conn.request(method, path, body=payload, headers=headers)
                answer = conn.getresponse()
                raw = answer.read(MAX_ANSWER + 1)
            except (OSError, http.client.HTTPException, ssl.SSLError):
                raise LinkError(
                    "unreachable", "The reader stopped answering in the middle of a request."
                ) from None
            if len(raw) > MAX_ANSWER:
                raise LinkError("too_big", "The reader's answer is larger than the Hub reads.")
            try:
                data = json.loads(raw) if raw else {}
            except ValueError:
                data = {}
            return answer.status, data if isinstance(data, dict) else {}
        finally:
            conn.close()
