"""Command line: `python -m pocket_hub serve`."""

from __future__ import annotations

import argparse
import sys
from collections.abc import Sequence
from pathlib import Path

from . import __version__
from .backup_flow import BackupFlow
from .devices import DEFAULT_SCENARIO, SCENARIOS, SimulatedSource
from .esptool_exec import SubprocessRunner
from .firmware import BadRelease, build_manifest, is_compatible, verify_folder, write_manifest
from .hardware import default_esptool, run_phase
from .mydevice import MyDevice
from .operations import OperationsService
from .reader_mcp import ReaderMcp
from .releases import Catalogue, HttpsTransport, default_data_dir
from .server import DEFAULT_PORT, HubServer
from .usb import UsbLister

USB_WORDS = {
    "read-only": "read-only list on demand (Windows registry; no port is opened)",
    "unsupported": "not listed (the read-only list works on Windows only in this version)",
    "off": "not listed (--no-usb)",
}


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="pocket_hub",
        description="Pocket Hub, the Desktop Hub of Pocket Brain. Serves on 127.0.0.1 only. "
        "Devices are simulated; real USB ports can be listed read-only on Windows; "
        "hardware actions are disabled in this version.",
    )
    parser.add_argument("--version", action="version", version=f"pocket-hub {__version__}")
    sub = parser.add_subparsers(dest="command", required=True)
    serve = sub.add_parser("serve", help="start the local page")
    serve.add_argument(
        "--port",
        type=int,
        default=DEFAULT_PORT,
        help=f"port on 127.0.0.1 (default {DEFAULT_PORT}, 0 = any free port)",
    )
    serve.add_argument(
        "--scenario", choices=sorted(SCENARIOS), default=DEFAULT_SCENARIO, help="simulated devices at start"
    )
    serve.add_argument(
        "--no-usb",
        action="store_true",
        help="do not offer the read-only list of real USB serial ports (Windows only)",
    )
    serve.add_argument(
        "--no-hardware",
        action="store_true",
        help="the page offers no real action on a reader: simulation only (Loop 024, D-070)",
    )
    serve.add_argument(
        "--data-dir",
        type=Path,
        default=None,
        help="where the Hub keeps verified firmware releases (default: a per-user folder)",
    )
    serve.add_argument(
        "--offline",
        action="store_true",
        help="never ask GitHub for releases; show only the ones on this computer",
    )

    verify = sub.add_parser("verify-release", help="check a release folder: manifest, SHA256SUMS, image")
    verify.add_argument("folder", type=Path)

    make = sub.add_parser("release-manifest", help="write pocket-brain-firmware.json into a release folder")
    make.add_argument("folder", type=Path)
    make.add_argument("--tag", required=True, help="release tag, for example rc6")
    make.add_argument(
        "--version", dest="fw_version", required=True, help="firmware version, for example 0.7.0"
    )
    make.add_argument("--upgrade-from", action="append", default=[], help="a release this one may replace")
    make.add_argument(
        "--built-by",
        choices=("release.sh", "release-draft"),
        default="release.sh",
        help="who built it: release.sh by hand, or the release-draft workflow",
    )

    imp = sub.add_parser(
        "import-release", help="copy a verified local release folder into the Hub's data folder"
    )
    imp.add_argument("folder", type=Path)
    imp.add_argument("--data-dir", type=Path, default=None)

    hw = sub.add_parser(
        "hardware",
        help="one phase of the approved procedure on the real reader: identify, backup or flash <tag>",
        description="Runs ONE phase on the real reader, after you type the plan's phrase. "
        "identify = flash-id; backup = read the whole flash twice; flash <tag> = write a verified "
        "release at 0x10000 after a fresh backup. See docs/x4pro-update-procedure.md.",
    )
    hw.add_argument("phase", choices=["identify", "backup", "flash"])
    hw.add_argument("tag", nargs="?", default="", help="for flash: the verified release, for example rc6")
    hw.add_argument(
        "--port", required=True, help='the port Windows lists as "possibly your X4 Pro", e.g. COM7'
    )
    hw.add_argument("--data-dir", type=Path, default=None)

    args = parser.parse_args(argv)
    if args.command == "hardware":
        if args.phase == "flash" and not args.tag:
            parser.error(
                "flash needs the tag of a verified release, for example: hardware flash rc6 --port COM7"
            )
        return run_phase(
            args.phase,
            args.tag,
            args.port,
            args.data_dir or default_data_dir(),
            UsbLister.for_this_computer(),
            SubprocessRunner(),
            default_esptool(),
        )
    if args.command == "verify-release":
        return _verify(args.folder)
    if args.command == "release-manifest":
        return _manifest(args.folder, args.tag, args.fw_version, tuple(args.upgrade_from), args.built_by)
    if args.command == "import-release":
        return _import(args.folder, args.data_dir or default_data_dir())
    return _serve(parser, args)


def _verify(folder: Path) -> int:
    try:
        checked = verify_folder(folder)
    except BadRelease as err:
        print(f"pocket-hub: not verified ({err.code}): {err.message}", file=sys.stderr)
        return 1
    m = checked.manifest
    print(f"release {m.tag} (version {m.version}): {IMAGE_WORDS.format(n=m.image_bytes, d=m.image_sha256)}")
    print(f"image header: chip {checked.image.chip}, IDF {checked.image.idf}")
    for check in checked.checks:
        mark = "ok " if check["ok"] else "NO "
        print(f"  {mark} {check['id']:<10} expected {check['expected']}, found {check['found']}")
    ok = is_compatible(list(checked.checks))
    print("compatible with the X4 Pro" if ok else "NOT compatible with the X4 Pro")
    return 0 if ok else 1


IMAGE_WORDS = "firmware.bin {n} bytes, SHA-256 {d}, equal to the manifest and to SHA256SUMS"


def _manifest(
    folder: Path, tag: str, version: str, upgrade_from: tuple[str, ...], built_by: str = "release.sh"
) -> int:
    try:
        manifest = build_manifest(folder, tag, version, upgrade_from, built_by)
    except BadRelease as err:
        print(f"pocket-hub: no manifest ({err.code}): {err.message}", file=sys.stderr)
        return 1
    print(f"pocket-hub: wrote {write_manifest(folder, manifest)}")
    return 0


def _import(folder: Path, data_dir: Path) -> int:
    try:
        release = Catalogue(None, data_dir).import_folder(folder)
    except BadRelease as err:
        print(f"pocket-hub: not imported ({err.code}): {err.message}", file=sys.stderr)
        return 1
    print(f"pocket-hub: release {release['tag']} verified and kept as a local build")
    print(f"pocket-hub: image SHA-256 {release['image_sha256']}")
    if "replaced" in release:
        print(
            f"pocket-hub: it replaces the {release['tag']} image kept before, "
            f"SHA-256 {release['replaced']['image_sha256']}: a plan made for that image is refused"
        )
    return 0


def _serve(parser: argparse.ArgumentParser, args: argparse.Namespace) -> int:
    if not 0 <= args.port <= 65535:
        parser.error("--port must be between 0 and 65535")
    source = SimulatedSource(args.scenario)
    try:
        usb = UsbLister.for_this_computer(enabled=not args.no_usb)
        catalogue = Catalogue(None if args.offline else HttpsTransport(), args.data_dir or default_data_dir())
        ops = OperationsService(source=source)
        backups = BackupFlow(source, args.data_dir or default_data_dir(), ops.journal, catalogue=catalogue)
        # The page's real actions (identify, backup) go through the terminal command's executor; the
        # runner that starts esptool is built here and handed over, never built by the page's code.
        mydevice = MyDevice(
            usb,
            args.data_dir or default_data_dir(),
            None if args.no_hardware else SubprocessRunner,
            default_esptool(),
            catalogue=catalogue,
        )
        # The reader's MCP server over Wi-Fi, read-only; simulated until the owner switches to real.
        reader_mcp = ReaderMcp(args.data_dir or default_data_dir())
        server = HubServer(args.port, source, ops, usb, catalogue, backups, mydevice, reader_mcp)
    except OSError as err:
        print(f"pocket-hub: cannot listen on 127.0.0.1:{args.port}: {err.strerror or err}", file=sys.stderr)
        print("pocket-hub: try another port, for example --port 0", file=sys.stderr)
        return 2
    if mydevice.state == "on":
        print(f"Pocket Hub {__version__} (simulated bench; real reader only from My device, on your click)")
        print(f"My device: identify and backup of the port you choose; real backups in {mydevice.folder}")
        print("My device: install and restore stay locked until you allow writes in the page")
    else:
        print(f"Pocket Hub {__version__} (simulated devices; hardware actions disabled)")
    print(f"Real USB ports: {USB_WORDS[usb.state]}")
    print(
        "Reader over Wi-Fi (MCP): simulated until you choose Real in My device; read-only tools only; "
        f"token kept with {reader_mcp.store.protection}"
    )
    print(f"Backups from the page: simulated reader and esptool, files in {backups.folder}")
    print(
        "Installs and rollbacks from the page: simulated reader and esptool, nothing is written to any reader"
    )
    print(
        "Firmware releases: "
        + ("this computer only (--offline)" if args.offline else "GitHub Releases, read only, when you ask")
    )
    print("Open this address in your browser. It holds this session's key: do not share it.")
    print(f"  {server.url}", flush=True)
    print("Press Ctrl+C to stop.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\npocket-hub: stopped.")
    finally:
        server.server_close()
    return 0
