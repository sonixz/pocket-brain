"""« Same reader », without keeping the reader's MAC address (D-073, proposed; Loop 025).

esptool's ``flash-id`` prints the chip's MAC. The Hub never keeps, shows or logs it. Instead it keeps
an HMAC-SHA-256 of it under a random key made once per computer and kept in the Hub's data folder
(``reader-key``, private). A backup record holds that HMAC; a restore is allowed only onto a reader
whose HMAC is the same. The HMAC means nothing without the key, and the key never leaves this
computer, so a record copied elsewhere does not tell which reader it came from.
"""

from __future__ import annotations

import hashlib
import hmac
import os
import re
import secrets
from pathlib import Path

KEY_FILE = "reader-key"
_MAC = re.compile(r"^MAC:\s*((?:[0-9a-f]{2}:){5}[0-9a-f]{2})\s*$", re.MULTILINE | re.IGNORECASE)


def mac_in(output: str) -> str:
    """The MAC esptool printed, lowercased, or ``""``. The caller must drop it once hashed."""
    match = _MAC.search(output)
    return match.group(1).lower() if match else ""


class ReaderRef:
    """Turns a MAC into the reference a backup record keeps."""

    def __init__(self, data_dir: Path) -> None:
        self.path = data_dir / KEY_FILE

    def _key(self) -> bytes:
        if self.path.is_file():
            key = bytes.fromhex(self.path.read_text(encoding="ascii").strip())
            if len(key) == 32:
                return key
            raise ValueError("the reader key is damaged: delete it, then identify and back up again")
        self.path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        key = secrets.token_bytes(32)
        # Created private: only this user may read it (on Windows, the folder is the user's own).
        with open(self.path, "x", encoding="ascii") as handle:
            handle.write(key.hex() + "\n")
        os.chmod(self.path, 0o600)
        return key

    def of(self, output: str) -> str:
        """The reference of the reader that printed `output`, or ``""`` when no MAC was printed."""
        mac = mac_in(output)
        if not mac:
            return ""
        return hmac.new(self._key(), mac.encode("ascii"), hashlib.sha256).hexdigest()
