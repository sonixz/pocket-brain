"""The firmware catalogue: GitHub Releases of Pocket Brain, and the verified copies on this computer.

What it does, and all it does:

- **Reads** the list of published releases of one repository from ``api.github.com`` (GET, without
  an account or any secret). Drafts are never visible without an account, so never listed.
- **Downloads**, when the owner asks for one release, three files: its manifest, its
  ``SHA256SUMS`` and its ``firmware.bin``. Each is size-capped before it is read, the address must be
  HTTPS on a GitHub host from a fixed list (redirects included), and the files land in a folder of
  the Hub's own data directory. The release is then checked by ``firmware.verify_folder``; a release
  that fails is deleted, never kept half-way.
- **Imports** a release folder already on this computer (a local build by ``firmware/release.sh``),
  under the same checks. It is labelled « local build », never « published ».

It never publishes, uploads, deletes anything on GitHub, runs a downloaded file, or talks to a
device. A verified image is only ever a file the Hub can name in a plan, and plans only rehearse.
"""

from __future__ import annotations

import json
import os
import re
import shutil
import sys
import threading
import time
import urllib.error
import urllib.request
from collections.abc import Callable
from pathlib import Path
from typing import Any, Protocol
from urllib.parse import urlsplit

from . import __version__
from .firmware import (
    IMAGE_NAME,
    MANIFEST_NAME,
    MAX_MANIFEST_BYTES,
    MAX_SUMS_BYTES,
    SUMS_NAME,
    X4PRO,
    BadRelease,
    Verified,
    compatibility,
    is_compatible,
    parse_manifest,
    verify_folder,
)

REPOSITORY = "sonixz/pocket-brain"
API = "https://api.github.com"
# Where GitHub serves release lists and their files. Nothing else is ever fetched.
ALLOWED_HOSTS = frozenset(
    {"api.github.com", "github.com", "objects.githubusercontent.com", "release-assets.githubusercontent.com"}
)
MAX_LIST_BYTES = 512 * 1024
LIST_TTL_S = 300
TIMEOUT_S = 30
MAX_RELEASES = 20
_TAG = re.compile(r"[a-z0-9][a-z0-9.\-]{0,31}")


class FetchError(Exception):
    def __init__(self, code: str, message: str) -> None:
        super().__init__(message)
        self.code = code
        self.message = message


class Transport(Protocol):
    """GET one HTTPS address, at most `max_bytes`; raises FetchError."""

    def get(self, url: str, max_bytes: int, accept: str) -> bytes: ...


def check_url(url: str) -> None:
    parts = urlsplit(url)
    if parts.scheme != "https" or parts.hostname not in ALLOWED_HOSTS or parts.username or parts.port:
        raise FetchError(
            "bad_host", f"The Hub fetches only HTTPS addresses on GitHub, not {parts.hostname!r}."
        )


class _CheckedRedirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req: Any, fp: Any, code: int, msg: str, headers: Any, newurl: str) -> Any:
        check_url(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


class HttpsTransport:
    """The real network: urllib over HTTPS with the system's certificate authorities."""

    def __init__(self) -> None:
        self._opener = urllib.request.build_opener(_CheckedRedirects())

    def get(self, url: str, max_bytes: int, accept: str) -> bytes:
        check_url(url)
        request = urllib.request.Request(  # noqa: S310 (scheme and host checked above)
            url, headers={"Accept": accept, "User-Agent": f"pocket-hub/{__version__}"}, method="GET"
        )
        try:
            with self._opener.open(request, timeout=TIMEOUT_S) as answer:
                body: bytes = answer.read(max_bytes + 1)
        except urllib.error.HTTPError as err:
            if err.code in (403, 429):
                raise FetchError(
                    "rate_limited", "GitHub refused for now (rate limit). Try again later."
                ) from None
            if err.code == 404:
                raise FetchError("not_found", "GitHub has no such repository or file.") from None
            raise FetchError("http_error", f"GitHub answered HTTP {err.code}.") from None
        except (urllib.error.URLError, TimeoutError, OSError) as err:
            reason = getattr(err, "reason", err)
            if isinstance(reason, FetchError):
                raise reason from None
            raise FetchError("offline", "GitHub could not be reached from this computer.") from None
        if len(body) > max_bytes:
            raise FetchError("too_large", f"The file is larger than {max_bytes} bytes: not downloaded.")
        return body


def default_data_dir() -> Path:
    """Where the Hub keeps its files: per user, outside any repository."""
    if sys.platform == "win32":
        base = os.environ.get("LOCALAPPDATA") or str(Path.home() / "AppData" / "Local")
        return Path(base) / "PocketHub"
    base = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(base) / "pocket-hub"


class Catalogue:
    """The releases GitHub lists, and the verified ones on this computer. Thread-safe."""

    def __init__(
        self,
        transport: Transport | None,
        data_dir: Path,
        repository: str = REPOSITORY,
        clock: Callable[[], float] = time.monotonic,
    ) -> None:
        self._transport = transport
        self._dir = data_dir / "firmware"
        self._repository = repository
        self._clock = clock
        self._lock = threading.Lock()
        self._listed: dict[str, Any] | None = None
        self._listed_at = -1e18
        self._assets: dict[str, dict[str, str]] = {}

    @property
    def folder(self) -> Path:
        return self._dir

    @property
    def online(self) -> bool:
        return self._transport is not None

    # --- what GitHub lists ---------------------------------------------------------------

    def releases(self, refresh: bool = False) -> dict[str, Any]:
        with self._lock:
            if self._transport is None:
                return {"state": "off", "repository": self._repository, "releases": []}
            if not refresh and self._listed is not None and self._clock() - self._listed_at < LIST_TTL_S:
                return self._listed
            try:
                listed = self._fetch_list(self._transport)
            except FetchError as err:
                return {
                    "state": "error",
                    "error": err.code,
                    "message": err.message,
                    "repository": self._repository,
                    "releases": [],
                }
            self._listed, self._listed_at = listed, self._clock()
            return listed

    def _fetch_list(self, transport: Transport) -> dict[str, Any]:
        url = f"{API}/repos/{self._repository}/releases?per_page={MAX_RELEASES}"
        raw = transport.get(url, MAX_LIST_BYTES, "application/vnd.github+json")
        try:
            items = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            raise FetchError("bad_answer", "GitHub's answer is not JSON.") from None
        if not isinstance(items, list):
            raise FetchError("bad_answer", "GitHub's answer is not a list of releases.")
        out = []
        self._assets = {}
        verified = {v["tag"] for v in self._local_unlocked()}
        for item in items[:MAX_RELEASES]:
            if not isinstance(item, dict) or item.get("draft"):
                continue
            tag = item.get("tag_name")
            if not isinstance(tag, str) or not _TAG.fullmatch(tag):
                continue
            assets = {
                a["name"]: a["browser_download_url"]
                for a in item.get("assets") or []
                if isinstance(a, dict)
                and isinstance(a.get("name"), str)
                and isinstance(a.get("browser_download_url"), str)
            }
            entry: dict[str, Any] = {
                "tag": tag,
                "title": str(item.get("name") or tag)[:80],
                "published_at": str(item.get("published_at") or "")[:20],
                "prerelease": bool(item.get("prerelease")),
                "page": self._page(item.get("html_url"), tag),
                "downloaded": tag in verified,
                "has_image": IMAGE_NAME in assets,
            }
            if MANIFEST_NAME not in assets:
                entry["manifest"] = "missing"
            else:
                try:
                    manifest = parse_manifest(
                        transport.get(assets[MANIFEST_NAME], MAX_MANIFEST_BYTES, "application/octet-stream")
                    )
                except (BadRelease, FetchError) as err:
                    entry["manifest"] = "invalid"
                    entry["problem"] = err.code
                else:
                    if manifest.tag != tag:
                        entry["manifest"] = "invalid"
                        entry["problem"] = "tag_mismatch"
                    else:
                        checks = compatibility(manifest)
                        entry.update(
                            manifest="ok",
                            version=manifest.version,
                            image_bytes=manifest.image_bytes,
                            image_sha256=manifest.image_sha256,
                            checks=checks,
                            compatible=is_compatible(checks),
                            upgrade_from=list(manifest.upgrade_from),
                        )
                        self._assets[tag] = assets
            out.append(entry)
        return {"state": "ok", "repository": self._repository, "releases": out}

    def _page(self, url: object, tag: str) -> str:
        expected = f"https://github.com/{self._repository}/releases/tag/{tag}"
        return expected if url == expected else ""

    # --- bringing one release to this computer ------------------------------------------------

    def download(self, tag: str) -> dict[str, Any]:
        if not _TAG.fullmatch(tag):
            raise BadRelease("bad_tag", "That is not a release tag.")
        with self._lock:
            if self._transport is None:
                raise BadRelease("offline_mode", "The Hub was started without network access to GitHub.")
            assets = self._assets.get(tag)
            if assets is None:
                raise BadRelease("not_listed", "List the releases first; this one has no usable manifest.")
            for name in (MANIFEST_NAME, SUMS_NAME, IMAGE_NAME):
                if name not in assets:
                    raise BadRelease("incomplete_release", f"The release has no {name}.")
            stage = self._stage(tag)
            try:
                limits = {
                    MANIFEST_NAME: MAX_MANIFEST_BYTES,
                    SUMS_NAME: MAX_SUMS_BYTES,
                    IMAGE_NAME: X4PRO["app_max_bytes"],
                }
                for name, limit in limits.items():
                    try:
                        body = self._transport.get(assets[name], int(limit), "application/octet-stream")
                    except FetchError as err:
                        raise BadRelease(err.code, err.message) from None
                    (stage / name).write_bytes(body)
                verified = self._accept(stage, tag, "github")
            finally:
                shutil.rmtree(stage, ignore_errors=True)
            self._listed = None  # « downloaded » changed
            return verified

    def import_folder(self, folder: Path) -> dict[str, Any]:
        """A release folder made on this computer (``firmware/release.sh``), checked then copied."""
        checked = verify_folder(folder)
        with self._lock:
            stage = self._stage(checked.manifest.tag)
            try:
                for name in (MANIFEST_NAME, SUMS_NAME, IMAGE_NAME):
                    shutil.copyfile(folder / name, stage / name)
                return self._accept(stage, checked.manifest.tag, "local")
            finally:
                shutil.rmtree(stage, ignore_errors=True)

    def _stage(self, tag: str) -> Path:
        self._dir.mkdir(parents=True, exist_ok=True)
        stage = self._dir / f".partial-{tag}"
        shutil.rmtree(stage, ignore_errors=True)
        stage.mkdir()
        return stage

    def _accept(self, stage: Path, tag: str, origin: str) -> dict[str, Any]:
        checked = verify_folder(stage)
        if checked.manifest.tag != tag:
            raise BadRelease("tag_mismatch", "The manifest names another release.")
        if not is_compatible(list(checked.checks)):
            raise BadRelease("not_compatible", "This release is not for the X4 Pro: not kept.")
        (stage / "origin").write_text(origin + "\n", encoding="utf-8")
        final = self._dir / tag
        before = self._kept_image(final)
        shutil.rmtree(final, ignore_errors=True)
        stage.rename(final)
        out = {**checked.to_json(), "origin": origin}
        if before is not None and before != checked.manifest.image_sha256:
            # Two builds can carry one tag (Loop 022a rebuilt rc6): say which image went away.
            out["replaced"] = {"image_sha256": before}
        return out

    def _kept_image(self, folder: Path) -> str | None:
        """The image digest the manifest of a kept release names, or None when there is none to read."""
        try:
            return parse_manifest((folder / MANIFEST_NAME).read_bytes()).image_sha256
        except (OSError, BadRelease):
            return None

    # --- what is on this computer ------------------------------------------------------------

    def local(self) -> list[dict[str, Any]]:
        with self._lock:
            return self._local_unlocked()

    def _local_unlocked(self) -> list[dict[str, Any]]:
        if not self._dir.is_dir():
            return []
        out = []
        for folder in sorted(self._dir.iterdir()):
            if not folder.is_dir() or folder.name.startswith(".") or not _TAG.fullmatch(folder.name):
                continue
            origin_file = folder / "origin"
            origin = origin_file.read_text(encoding="utf-8").strip() if origin_file.is_file() else "unknown"
            try:
                checked: Verified = verify_folder(folder)  # recomputed every time: a changed file shows
            except BadRelease as err:
                out.append({"tag": folder.name, "origin": origin, "problem": err.code, "compatible": False})
                continue
            out.append(
                {**checked.to_json(), "origin": origin if origin in {"github", "local"} else "unknown"}
            )
        return out

    def find_image(self, sha256: str) -> dict[str, Any] | None:
        """The verified local release whose image has this SHA-256, if any."""
        return next(
            (r for r in self.local() if r.get("image_sha256") == sha256 and r.get("compatible")), None
        )
