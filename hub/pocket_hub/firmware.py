"""Firmware releases as files: the manifest format, the image header, and what « compatible » means.

Everything here reads bytes that are already on this computer. Nothing here talks to a device
or to the network; ``releases.py`` fetches, this module judges.

A release of Pocket Brain for the X4 Pro is a folder (or a GitHub Release) holding:

- ``firmware.bin``: the app image, the only file ever meant for the reader, written at 0x10000;
- ``pocket-brain-firmware.json``: its manifest, format ``pocket-brain-firmware/1`` (below);
- ``SHA256SUMS``: the SHA-256 of every file of the release, ``sha256sum -c`` style;
- optionally ``build-info.json``, ``firmware.elf`` and the source bundle, which the Hub never needs.

The manifest says what the image is and what it may be written to. The Hub believes none of it on
its own: the image's size and SHA-256 are recomputed, they must agree with the manifest and with
``SHA256SUMS``, and the image's own header must say ESP32-S3 and carry an app description.
"""

from __future__ import annotations

import hashlib
import json
import re
import struct
from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from .operations import APP_OFFSET, APP_SLOT_SIZE, FLASH_SIZE

MANIFEST_FORMAT = "pocket-brain-firmware/1"
MANIFEST_NAME = "pocket-brain-firmware.json"
IMAGE_NAME = "firmware.bin"
SUMS_NAME = "SHA256SUMS"
MAX_MANIFEST_BYTES = 64 * 1024
MAX_SUMS_BYTES = 16 * 1024

# The one hardware profile the Hub knows. Every value is established in docs/x4pro-flash-map.md
# and docs/hardware-audit.md; the app slot is CrossPoint's own size gate (6 553 600 bytes).
X4PRO: dict[str, Any] = {
    "board": "xteink-x4pro",
    "chip": "esp32s3",
    "flash_bytes": FLASH_SIZE,
    "app_offset": APP_OFFSET,
    "app_max_bytes": APP_SLOT_SIZE,
}

ESP_IMAGE_MAGIC = 0xE9
ESP32S3_CHIP_ID = 9
APP_DESC_MAGIC = 0xABCD5432
CHIP_NAMES = {
    0: "esp32",
    2: "esp32s2",
    5: "esp32c3",
    9: "esp32s3",
    12: "esp32c2",
    13: "esp32c6",
    16: "esp32h2",
}

_HEX64 = re.compile(r"[0-9a-f]{64}")
_HEX40 = re.compile(r"[0-9a-f]{40}")
_TAG = re.compile(r"[a-z0-9][a-z0-9.\-]{0,31}")
_FILE = re.compile(r"[A-Za-z0-9][A-Za-z0-9._\-]{0,127}")
_VERSION = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+(?:[-+][A-Za-z0-9.\-]+)?")


class BadRelease(Exception):  # noqa: N818 (a verdict, not a crash)
    """A file or a manifest the Hub will not use. `code` is stable, `message` is for people."""

    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code
        self.message = message


# --- the manifest ----------------------------------------------------------------------------


@dataclass(frozen=True)
class Manifest:
    tag: str
    version: str
    channel: str
    name: str
    pocket_brain_commit: str
    crosspoint_commit: str
    image_bytes: int
    image_sha256: str
    board: str
    chip: str
    flash_bytes: int
    app_offset: int
    app_max_bytes: int
    method: str
    keeps: tuple[str, ...]
    upgrade_from: tuple[str, ...]
    files: tuple[tuple[str, int, str], ...]  # (name, bytes, sha256)
    # Optional, written by release.sh since Loop 021: how to rebuild the same bytes.
    provenance: tuple[tuple[str, str | int], ...] = ()

    def to_json(self) -> dict[str, Any]:
        out = self._json()
        if self.provenance:
            out["provenance"] = dict(self.provenance)
        return out

    def _json(self) -> dict[str, Any]:
        return {
            "format": MANIFEST_FORMAT,
            "tag": self.tag,
            "version": self.version,
            "channel": self.channel,
            "name": self.name,
            "pocket_brain_commit": self.pocket_brain_commit,
            "crosspoint_commit": self.crosspoint_commit,
            "image": {
                "file": IMAGE_NAME,
                "bytes": self.image_bytes,
                "sha256": self.image_sha256,
                "offset": f"{self.app_offset:#x}",
            },
            "hardware": {
                "board": self.board,
                "chip": self.chip,
                "flash_bytes": self.flash_bytes,
                "app_offset": f"{self.app_offset:#x}",
                "app_max_bytes": self.app_max_bytes,
            },
            "install": {"method": self.method, "keeps": list(self.keeps)},
            "upgrade_from": list(self.upgrade_from),
            "files": [{"name": n, "bytes": b, "sha256": s} for n, b, s in self.files],
        }


def _need(cond: bool, field: str, what: str) -> None:
    if not cond:
        raise BadRelease("bad_manifest", f"Manifest field {field}: {what}.")


def _obj(data: Mapping[str, Any], key: str) -> Mapping[str, Any]:
    value = data.get(key)
    if not isinstance(value, Mapping):
        raise BadRelease("bad_manifest", f"Manifest field {key}: must be an object.")
    return value


def _int(data: Mapping[str, Any], key: str, where: str) -> int:
    value = data.get(key)
    if isinstance(value, bool) or not isinstance(value, int) or value < 0:
        raise BadRelease("bad_manifest", f"Manifest field {where}.{key}: a whole number.")
    return value


def _str(data: Mapping[str, Any], key: str, where: str, pattern: re.Pattern[str] | None = None) -> str:
    value = data.get(key)
    if not isinstance(value, str) or not 0 < len(value) <= 200:
        raise BadRelease("bad_manifest", f"Manifest field {where}{key}: a short text.")
    if pattern is not None:
        _need(
            pattern.fullmatch(value) is not None,
            f"{where}{key}",
            f"does not have the expected form ({value!r})",
        )
    return value


_PIO = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+[A-Za-z0-9.\-]*")
PROVENANCE_BUILDERS = ("release.sh", "release-draft")


def _provenance(data: Mapping[str, Any]) -> tuple[tuple[str, str | int], ...]:
    """The optional ``provenance`` object: every field required once it is there, nothing else."""
    if "provenance" not in data:
        return ()
    prov = _obj(data, "provenance")
    allowed = {"freeink_sdk_commit", "source_date_epoch", "platformio_core", "built_by"}
    _need(set(prov) <= allowed, "provenance", "only " + ", ".join(sorted(allowed)))
    built_by = _str(prov, "built_by", "provenance.")
    _need(built_by in PROVENANCE_BUILDERS, "provenance.built_by", " or ".join(PROVENANCE_BUILDERS))
    epoch = _int(prov, "source_date_epoch", "provenance")
    return (
        ("freeink_sdk_commit", _str(prov, "freeink_sdk_commit", "provenance.", _HEX40)),
        ("source_date_epoch", epoch),
        ("platformio_core", _str(prov, "platformio_core", "provenance.", _PIO)),
        ("built_by", built_by),
    )


def _offset(text: str, field: str) -> int:
    _need(re.fullmatch(r"0x[0-9a-f]+", text) is not None, field, "a lowercase hex address such as 0x10000")
    return int(text, 16)


_KEYS = {
    "": {
        "format",
        "tag",
        "version",
        "channel",
        "name",
        "pocket_brain_commit",
        "crosspoint_commit",
        "image",
        "hardware",
        "install",
        "upgrade_from",
        "files",
        "provenance",
    },
    "image.": {"file", "bytes", "sha256", "offset"},
    "hardware.": {"board", "chip", "flash_bytes", "app_offset", "app_max_bytes"},
    "install.": {"method", "keeps"},
}
_FILE_KEYS = {"name", "bytes", "sha256"}


def _only(data: Mapping[str, Any], allowed: set[str], where: str) -> None:
    """A field this Hub does not know is refused: it might ask for something the Hub would not do."""
    unknown = sorted(set(data) - allowed)
    _need(not unknown, where + ",".join(unknown)[:60], "unknown field")


def parse_manifest(raw: bytes) -> Manifest:
    """Strict reading of ``pocket-brain-firmware/1``. Unknown formats and missing fields refuse."""
    if len(raw) > MAX_MANIFEST_BYTES:
        raise BadRelease("bad_manifest", "The manifest is larger than 64 KB.")
    try:
        data = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError):
        raise BadRelease("bad_manifest", "The manifest is not valid JSON.") from None
    if not isinstance(data, dict):
        raise BadRelease("bad_manifest", "The manifest must be a JSON object.")
    if data.get("format") != MANIFEST_FORMAT:
        raise BadRelease(
            "unknown_format", f"Not a {MANIFEST_FORMAT} manifest: {str(data.get('format'))[:40]!r}."
        )
    image = _obj(data, "image")
    hardware = _obj(data, "hardware")
    install = _obj(data, "install")
    for where, part in (("", data), ("image.", image), ("hardware.", hardware), ("install.", install)):
        _only(part, _KEYS[where], where)
    _need(image.get("file") == IMAGE_NAME, "image.file", f"must be {IMAGE_NAME}")
    image_offset = _offset(_str(image, "offset", "image."), "image.offset")
    app_offset = _offset(_str(hardware, "app_offset", "hardware."), "hardware.app_offset")
    _need(image_offset == app_offset, "image.offset", "must equal hardware.app_offset")
    keeps: Any = install.get("keeps")
    _need(
        isinstance(keeps, list) and all(isinstance(k, str) for k in keeps), "install.keeps", "a list of names"
    )
    upgrade: Any = data.get("upgrade_from", [])
    if not isinstance(upgrade, list) or not all(isinstance(t, str) and _TAG.fullmatch(t) for t in upgrade):
        raise BadRelease("bad_manifest", "Manifest field upgrade_from: a list of release tags.")
    files_raw = data.get("files")
    if not isinstance(files_raw, list) or not 0 < len(files_raw) <= 16:
        raise BadRelease("bad_manifest", "Manifest field files: a list of 1 to 16 files.")
    files = []
    for index, entry in enumerate(files_raw):
        _need(isinstance(entry, Mapping), f"files[{index}]", "must be an object")
        _only(entry, _FILE_KEYS, f"files[{index}].")
        files.append(
            (
                _str(entry, "name", f"files[{index}].", _FILE),
                _int(entry, "bytes", f"files[{index}]"),
                _str(entry, "sha256", f"files[{index}].", _HEX64),
            )
        )
    manifest = Manifest(
        tag=_str(data, "tag", "", _TAG),
        version=_str(data, "version", "", _VERSION),
        channel=_str(data, "channel", ""),
        name=_str(data, "name", "", _FILE),
        pocket_brain_commit=_str(data, "pocket_brain_commit", "", _HEX40),
        crosspoint_commit=_str(data, "crosspoint_commit", "", _HEX40),
        image_bytes=_int(image, "bytes", "image"),
        image_sha256=_str(image, "sha256", "image.", _HEX64),
        board=_str(hardware, "board", "hardware."),
        chip=_str(hardware, "chip", "hardware."),
        flash_bytes=_int(hardware, "flash_bytes", "hardware"),
        app_offset=app_offset,
        app_max_bytes=_int(hardware, "app_max_bytes", "hardware"),
        method=_str(install, "method", "install."),
        keeps=tuple(str(k) for k in keeps),
        upgrade_from=tuple(str(t) for t in upgrade),
        files=tuple(files),
        provenance=_provenance(data),
    )
    listed = {name: (size, digest) for name, size, digest in manifest.files}
    _need(
        listed.get(IMAGE_NAME) == (manifest.image_bytes, manifest.image_sha256),
        "files",
        f"must list {IMAGE_NAME} with the same size and SHA-256 as image",
    )
    _need(
        MANIFEST_NAME not in listed and SUMS_NAME not in listed, "files", "cannot list itself or SHA256SUMS"
    )
    return manifest


# --- the image itself ------------------------------------------------------------------------


@dataclass(frozen=True)
class ImageInfo:
    chip: str
    segments: int
    project: str
    version: str
    idf: str


def read_image_header(head: bytes) -> ImageInfo:
    """The ESP-IDF image header and app description, from the first 512 bytes of an app image."""
    if len(head) < 24 or head[0] != ESP_IMAGE_MAGIC:
        raise BadRelease(
            "not_an_app_image", "The file does not start like an ESP32 app image (no 0xE9 byte)."
        )
    chip_id = struct.unpack("<H", head[12:14])[0]
    p = 24 + 8  # the image header, then the first segment's header
    if len(head) < p + 144 or struct.unpack("<I", head[p : p + 4])[0] != APP_DESC_MAGIC:
        raise BadRelease("not_an_app_image", "The image has no ESP-IDF app description: it is not an app.")

    def text(raw: bytes) -> str:
        return raw.split(b"\0", 1)[0].decode("utf-8", errors="replace")[:32]

    return ImageInfo(
        chip=CHIP_NAMES.get(chip_id, f"unknown ({chip_id})"),
        segments=head[1],
        version=text(head[p + 16 : p + 48]),
        project=text(head[p + 48 : p + 80]),
        idf=text(head[p + 112 : p + 144]),
    )


def parse_sums(raw: bytes) -> dict[str, str]:
    """``SHA256SUMS`` -> {file name: digest}. Lines that do not have the form are refused."""
    if len(raw) > MAX_SUMS_BYTES:
        raise BadRelease("bad_sums", "SHA256SUMS is larger than 16 KB.")
    out: dict[str, str] = {}
    for line in raw.decode("utf-8", errors="replace").splitlines():
        if not line.strip():
            continue
        match = re.fullmatch(r"([0-9a-f]{64}) [ *]([A-Za-z0-9][A-Za-z0-9._\-]{0,127})", line.strip())
        if not match:
            raise BadRelease("bad_sums", "SHA256SUMS has a line that is not « digest  name ».")
        out[match.group(2)] = match.group(1)
    return out


# --- what « compatible » means ---------------------------------------------------------------


def compatibility(manifest: Manifest, image: ImageInfo | None = None) -> list[dict[str, Any]]:
    """Every check, passed or not, in a fixed order. The page shows them all; none is skipped."""
    checks: list[dict[str, Any]] = []

    def check(check_id: str, ok: bool, expected: object, found: object) -> None:
        checks.append({"id": check_id, "ok": bool(ok), "expected": str(expected), "found": str(found)})

    check("board", manifest.board == X4PRO["board"], X4PRO["board"], manifest.board)
    check("chip", manifest.chip == X4PRO["chip"], X4PRO["chip"], manifest.chip)
    check("flash", manifest.flash_bytes == X4PRO["flash_bytes"], X4PRO["flash_bytes"], manifest.flash_bytes)
    check(
        "offset", manifest.app_offset == X4PRO["app_offset"], f"{APP_OFFSET:#x}", f"{manifest.app_offset:#x}"
    )
    check(
        "fits",
        0 < manifest.image_bytes <= min(manifest.app_max_bytes, X4PRO["app_max_bytes"]),
        f"at most {X4PRO['app_max_bytes']} bytes",
        manifest.image_bytes,
    )
    check("method", manifest.method == "app-only", "app-only", manifest.method)
    kept = {"bootloader", "partition-table", "nvs", "otadata"}
    check(
        "keeps", kept <= set(manifest.keeps), ", ".join(sorted(kept)), ", ".join(manifest.keeps) or "nothing"
    )
    if image is not None:
        check("image_chip", image.chip == X4PRO["chip"], X4PRO["chip"], image.chip)
    return checks


def is_compatible(checks: list[dict[str, Any]]) -> bool:
    return bool(checks) and all(c["ok"] for c in checks)


# --- a release folder on disk ----------------------------------------------------------------


def file_digest(path: Path, limit: int) -> tuple[int, str]:
    """(size, SHA-256) of a file read in blocks; refuses past `limit` bytes."""
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as handle:
        while block := handle.read(1 << 16):
            size += len(block)
            if size > limit:
                raise BadRelease("too_large", f"{path.name} is larger than {limit} bytes.")
            digest.update(block)
    return size, digest.hexdigest()


@dataclass(frozen=True)
class Verified:
    """A release folder whose image the Hub recomputed and found equal to what it claims."""

    manifest: Manifest
    image: ImageInfo
    checks: tuple[dict[str, Any], ...]

    def to_json(self) -> dict[str, Any]:
        return {
            "tag": self.manifest.tag,
            "version": self.manifest.version,
            "channel": self.manifest.channel,
            "image_bytes": self.manifest.image_bytes,
            "image_sha256": self.manifest.image_sha256,
            "image": {
                "chip": self.image.chip,
                "project": self.image.project,
                "version": self.image.version,
                "idf": self.image.idf,
            },
            "checks": list(self.checks),
            "compatible": is_compatible(list(self.checks)),
            "upgrade_from": list(self.manifest.upgrade_from),
            "pocket_brain_commit": self.manifest.pocket_brain_commit,
            "crosspoint_commit": self.manifest.crosspoint_commit,
            "provenance": dict(self.manifest.provenance),
        }


def verify_folder(folder: Path) -> Verified:
    """Checks a release folder: manifest, SHA256SUMS, image size, image SHA-256, image header.

    Only the files the Hub needs are read in full: the image (at most the app slot) and the two
    small text files. Other files listed in SHA256SUMS are not required to be present."""
    manifest_path = folder / MANIFEST_NAME
    if not manifest_path.is_file():
        raise BadRelease("no_manifest", f"No {MANIFEST_NAME} in this release.")
    manifest = parse_manifest(manifest_path.read_bytes()[: MAX_MANIFEST_BYTES + 1])
    sums_path = folder / SUMS_NAME
    if not sums_path.is_file():
        raise BadRelease("no_sums", f"No {SUMS_NAME} in this release.")
    sums = parse_sums(sums_path.read_bytes()[: MAX_SUMS_BYTES + 1])
    if sums.get(IMAGE_NAME) != manifest.image_sha256:
        raise BadRelease("sums_mismatch", f"SHA256SUMS and the manifest disagree about {IMAGE_NAME}.")
    manifest_sum = sums.get(MANIFEST_NAME)
    if manifest_sum is not None and manifest_sum != hashlib.sha256(manifest_path.read_bytes()).hexdigest():
        raise BadRelease("sums_mismatch", f"SHA256SUMS does not match {MANIFEST_NAME}.")
    image_path = folder / IMAGE_NAME
    if not image_path.is_file():
        raise BadRelease("no_image", f"No {IMAGE_NAME} in this release.")
    size, digest = file_digest(image_path, X4PRO["app_max_bytes"])
    if size != manifest.image_bytes:
        raise BadRelease(
            "size_mismatch", f"{IMAGE_NAME} is {size} bytes; the manifest says {manifest.image_bytes}."
        )
    if digest != manifest.image_sha256:
        raise BadRelease("digest_mismatch", f"The SHA-256 of {IMAGE_NAME} is not the one the manifest gives.")
    with image_path.open("rb") as handle:
        info = read_image_header(handle.read(512))
    return Verified(manifest=manifest, image=info, checks=tuple(compatibility(manifest, info)))


# --- making a manifest (used by firmware/release.sh) -----------------------------------------

MAX_RELEASE_FILE_BYTES = 512 * 1024 * 1024


def build_manifest(
    folder: Path,
    tag: str,
    version: str,
    upgrade_from: tuple[str, ...] = (),
    built_by: str = "release.sh",
) -> Manifest:
    """The manifest of a release folder made by ``firmware/release.sh``, from its own files.

    Commits come from ``build-info.json``; sizes and digests are computed here; the chip comes from
    the image's own header. The result is read back through ``parse_manifest`` and must be
    compatible with the X4 Pro, or nothing is returned."""
    info_path = folder / "build-info.json"
    if not info_path.is_file():
        raise BadRelease("no_build_info", "No build-info.json in this folder: is it a release folder?")
    info = json.loads(info_path.read_text(encoding="utf-8"))
    if info.get("pocket_brain_dirty"):
        raise BadRelease("dirty_build", "This build was made from uncommitted changes: no manifest for it.")
    files = []
    for path in sorted(folder.iterdir()):
        if path.name in {MANIFEST_NAME, SUMS_NAME} or not path.is_file():
            continue
        size, digest = file_digest(path, MAX_RELEASE_FILE_BYTES)
        files.append({"name": path.name, "bytes": size, "sha256": digest})
    image = next((f for f in files if f["name"] == IMAGE_NAME), None)
    if image is None:
        raise BadRelease("no_image", f"No {IMAGE_NAME} in this folder.")
    with (folder / IMAGE_NAME).open("rb") as handle:
        header = read_image_header(handle.read(512))
    draft = {
        "format": MANIFEST_FORMAT,
        "tag": tag,
        "version": version,
        "channel": "rc" if tag.startswith("rc") else "release",
        "name": f"pocket-brain-x4pro-{tag}",
        "pocket_brain_commit": info.get("pocket_brain_commit", ""),
        "crosspoint_commit": info.get("crosspoint_commit", ""),
        "image": {
            "file": IMAGE_NAME,
            "bytes": image["bytes"],
            "sha256": image["sha256"],
            "offset": f"{APP_OFFSET:#x}",
        },
        "hardware": {
            "board": X4PRO["board"],
            "chip": header.chip,
            "flash_bytes": X4PRO["flash_bytes"],
            "app_offset": f"{APP_OFFSET:#x}",
            "app_max_bytes": X4PRO["app_max_bytes"],
        },
        "install": {
            "method": "app-only",
            "keeps": ["bootloader", "partition-table", "nvs", "otadata", "littlefs"],
        },
        "upgrade_from": list(upgrade_from),
        "files": files,
    }
    if info.get("freeink_sdk_commit") and "source_date_epoch" in info and info.get("platformio_core"):
        draft["provenance"] = {
            "freeink_sdk_commit": info["freeink_sdk_commit"],
            "source_date_epoch": info["source_date_epoch"],
            "platformio_core": info["platformio_core"],
            "built_by": built_by,
        }
    manifest = parse_manifest(json.dumps(draft).encode("utf-8"))
    checks = compatibility(manifest, header)
    if not is_compatible(checks):
        failed = ", ".join(c["id"] for c in checks if not c["ok"])
        raise BadRelease("not_compatible", f"This image is not for the X4 Pro ({failed}).")
    return manifest


def write_manifest(folder: Path, manifest: Manifest) -> Path:
    path = folder / MANIFEST_NAME
    path.write_text(json.dumps(manifest.to_json(), indent=2) + "\n", encoding="utf-8")
    return path
