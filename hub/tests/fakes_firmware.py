"""Made-up firmware releases for tests: small fake images with a real ESP-IDF header shape.

Nothing here comes from a real build or a device. The image is a few kilobytes of a fixed pattern
behind the header fields the Hub reads (magic byte, chip id, app description).
"""

from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path
from typing import Any

from pocket_hub.firmware import APP_DESC_MAGIC, IMAGE_NAME, MANIFEST_NAME, SUMS_NAME

FAKE_COMMIT = "1" * 40
FAKE_CROSSPOINT = "2" * 40


def fake_image(chip_id: int = 9, size: int = 4096, version: str = "fake-1", magic: int = 0xE9) -> bytes:
    head = bytearray(24)
    head[0] = magic
    head[1] = 3
    head[12:14] = struct.pack("<H", chip_id)
    segment = bytes(8)
    desc = bytearray(256)
    desc[0:4] = struct.pack("<I", APP_DESC_MAGIC)
    desc[16 : 16 + len(version)] = version.encode()
    desc[48:58] = b"fake-proj\0"
    desc[112:119] = b"v5.5.5\0"
    body = bytes(head) + segment + bytes(desc)
    return body + bytes((i * 7) % 251 for i in range(size - len(body)))


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def manifest_for(_image: bytes, tag: str = "rc6", **override: Any) -> dict[str, Any]:
    image = _image
    data: dict[str, Any] = {
        "format": "pocket-brain-firmware/1",
        "tag": tag,
        "version": "0.7.0",
        "channel": "rc",
        "name": f"pocket-brain-x4pro-{tag}",
        "pocket_brain_commit": FAKE_COMMIT,
        "crosspoint_commit": FAKE_CROSSPOINT,
        "image": {"file": IMAGE_NAME, "bytes": len(image), "sha256": sha(image), "offset": "0x10000"},
        "hardware": {
            "board": "xteink-x4pro",
            "chip": "esp32s3",
            "flash_bytes": 16 * 1024 * 1024,
            "app_offset": "0x10000",
            "app_max_bytes": 6553600,
        },
        "install": {
            "method": "app-only",
            "keeps": ["bootloader", "partition-table", "nvs", "otadata", "littlefs"],
        },
        "upgrade_from": ["rc5"],
        "files": [{"name": IMAGE_NAME, "bytes": len(image), "sha256": sha(image)}],
    }
    for key, value in override.items():
        data[key] = value
    return data


def release_files(image: bytes | None = None, tag: str = "rc6", **override: Any) -> dict[str, bytes]:
    """The three files the Hub needs: manifest, SHA256SUMS (covering both others), image."""
    image = fake_image() if image is None else image
    manifest = json.dumps(manifest_for(image, tag, **override), indent=2).encode()
    sums = f"{sha(image)}  {IMAGE_NAME}\n{sha(manifest)}  {MANIFEST_NAME}\n".encode()
    return {MANIFEST_NAME: manifest, SUMS_NAME: sums, IMAGE_NAME: image}


def write_release(folder: Path, files: dict[str, bytes]) -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    for name, body in files.items():
        (folder / name).write_bytes(body)
    return folder


ASSET_BASE = "https://github.com/sonixz/pocket-brain/releases/download"


def github_listing(
    tags: dict[str, dict[str, bytes]], extra: list[dict[str, Any]] | None = None
) -> list[dict[str, Any]]:
    out = []
    for tag, files in tags.items():
        out.append(
            {
                "tag_name": tag,
                "name": f"Pocket Brain {tag}",
                "draft": False,
                "prerelease": True,
                "published_at": "2026-12-20T10:00:00Z",
                "html_url": f"https://github.com/sonixz/pocket-brain/releases/tag/{tag}",
                "assets": [{"name": n, "browser_download_url": f"{ASSET_BASE}/{tag}/{n}"} for n in files],
            }
        )
    return out + (extra or [])


class FakeTransport:
    """A GitHub that answers from a dict; records every address asked for."""

    def __init__(self, tags: dict[str, dict[str, bytes]], extra: list[dict[str, Any]] | None = None) -> None:
        self.tags = tags
        self.extra = extra
        self.asked: list[str] = []
        self.fail: Exception | None = None

    def get(self, url: str, max_bytes: int, accept: str) -> bytes:
        from pocket_hub.releases import FetchError, check_url

        check_url(url)
        self.asked.append(url)
        if self.fail is not None:
            raise self.fail
        if url.startswith("https://api.github.com/repos/sonixz/pocket-brain/releases"):
            body = json.dumps(github_listing(self.tags, self.extra)).encode()
        else:
            tag, name = url.removeprefix(ASSET_BASE + "/").split("/", 1)
            if tag not in self.tags or name not in self.tags[tag]:
                raise FetchError("not_found", "no such file")
            body = self.tags[tag][name]
        if len(body) > max_bytes:
            raise FetchError("too_large", "too large")
        return body
