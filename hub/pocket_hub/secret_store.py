"""Secrets kept on this computer (D-075, proposed; Loop 025).

One entry per secret, each in its own file under ``<data>/secrets``, and a fixed list of names:

- ``reader-mcp-token``: the bearer token the owner's X4 Pro gave this Hub when they approved the
  pairing on the reader. It reaches the reader only, never the page, a log, the journal, or any AI
  provider.
- ``openai-api-key``: reserved for the Pocket Habit AI Builder (later; nothing stores it yet). A
  separate entry, so a mistake with one can never hand out the other.

How a value is protected:

- **Windows:** DPAPI for the current Windows user (``CryptProtectData``), with the entry's name as
  extra entropy. Another Windows user, or the same file copied to another computer, cannot read it.
  This is the one module allowed to load native code (``ctypes``, ``crypt32`` and ``kernel32`` only);
  tests/test_safety.py holds it to that.
- **Elsewhere** (WSL, Linux, macOS, for development): a file readable by this user only (0600). It is
  **not encrypted**, and ``protection`` says so, so the page can say so.

The page may ask whether a secret is set (``has``) and ask to forget it. It never receives a value:
``get`` exists for the server side (reader_mcp.py) only.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path
from typing import Any

READER_MCP_TOKEN = "reader-mcp-token"  # noqa: S105 (the name of an entry, not a secret)
OPENAI_API_KEY = (
    "openai-api-key"  # reserved; the AI Builder is not built (docs/pocket-habit-ai-builder-integration.md)
)
NAMES = frozenset({READER_MCP_TOKEN, OPENAI_API_KEY})
MAX_BYTES = 4096


class SecretError(Exception):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code
        self.message = message


class _Dpapi:
    """CryptProtectData / CryptUnprotectData for the current user, through ctypes (Windows only)."""

    def __init__(self) -> None:
        import ctypes
        from ctypes import wintypes

        class Blob(ctypes.Structure):
            _fields_ = [  # noqa: RUF012 (ctypes reads this class attribute)
                ("cbData", wintypes.DWORD),
                ("pbData", ctypes.POINTER(ctypes.c_char)),
            ]

        self._ctypes = ctypes
        self._blob = Blob
        self._crypt32 = ctypes.windll.crypt32  # type: ignore[attr-defined,unused-ignore]  # windll exists on Windows only
        self._kernel32 = ctypes.windll.kernel32  # type: ignore[attr-defined,unused-ignore]  # windll exists on Windows only

    def _in(self, data: bytes) -> tuple[Any, Any]:
        buffer = self._ctypes.create_string_buffer(data, len(data))
        return self._blob(
            len(data), self._ctypes.cast(buffer, self._ctypes.POINTER(self._ctypes.c_char))
        ), buffer

    def _call(self, fn: object, data: bytes, entropy: bytes) -> bytes:
        ctypes = self._ctypes
        blob_in, keep_in = self._in(data)
        blob_entropy, keep_entropy = self._in(entropy)
        blob_out = self._blob()
        ui_forbidden = 0x1
        ok = fn(  # type: ignore[operator]
            ctypes.byref(blob_in),
            None,
            ctypes.byref(blob_entropy),
            None,
            None,
            ui_forbidden,
            ctypes.byref(blob_out),
        )
        del keep_in, keep_entropy
        if not ok:
            raise SecretError("secret_unreadable", "Windows could not protect or read the secret.")
        try:
            return bytes(ctypes.string_at(blob_out.pbData, blob_out.cbData))
        finally:
            self._kernel32.LocalFree(blob_out.pbData)

    def protect(self, data: bytes, entropy: bytes) -> bytes:
        return self._call(self._crypt32.CryptProtectData, data, entropy)

    def unprotect(self, data: bytes, entropy: bytes) -> bytes:
        # CryptUnprotectData takes a description pointer second; None is accepted the same way.
        return self._call(self._crypt32.CryptUnprotectData, data, entropy)


class SecretStore:
    """set, has, forget for the page; get for the server side only."""

    def __init__(self, data_dir: Path, use_dpapi: bool | None = None) -> None:
        self.folder = data_dir / "secrets"
        dpapi = sys.platform == "win32" if use_dpapi is None else use_dpapi
        self._dpapi = _Dpapi() if dpapi else None

    @property
    def protection(self) -> str:
        return "dpapi-user" if self._dpapi is not None else "file-0600-not-encrypted"

    def _path(self, name: str) -> Path:
        if name not in NAMES:
            raise SecretError("unknown_secret", "No such secret in this Hub.")
        return self.folder / f"{name}.secret"

    def set(self, name: str, value: str) -> None:
        path = self._path(name)
        raw = value.encode("utf-8")
        if not raw or len(raw) > MAX_BYTES:
            raise SecretError("bad_secret", "A secret is 1 to 4096 bytes.")
        stored = self._dpapi.protect(raw, name.encode()) if self._dpapi else raw
        self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        temp = path.with_suffix(".part")
        temp.unlink(missing_ok=True)
        # Created private from the first byte (0600 where the system has modes), then put in place.
        with open(temp, "xb") as handle:
            os.chmod(temp, 0o600)
            handle.write(stored)
        os.replace(temp, path)

    def has(self, name: str) -> bool:
        return self._path(name).is_file()

    def forget(self, name: str) -> bool:
        path = self._path(name)
        existed = path.is_file()
        path.unlink(missing_ok=True)
        return existed

    def get(self, name: str) -> str | None:
        """For the server side only: never put what this returns in an answer, a log or the journal."""
        path = self._path(name)
        if not path.is_file():
            return None
        stored = path.read_bytes()
        raw = self._dpapi.unprotect(stored, name.encode()) if self._dpapi else stored
        return raw.decode("utf-8")
