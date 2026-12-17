"""Command line: `python -m pocket_hub serve`."""

from __future__ import annotations

import argparse
import sys
from collections.abc import Sequence

from . import __version__
from .devices import DEFAULT_SCENARIO, SCENARIOS, SimulatedSource
from .operations import OperationsService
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
    args = parser.parse_args(argv)

    if not 0 <= args.port <= 65535:
        parser.error("--port must be between 0 and 65535")
    source = SimulatedSource(args.scenario)
    try:
        usb = UsbLister.for_this_computer(enabled=not args.no_usb)
        server = HubServer(args.port, source, OperationsService(source=source), usb)
    except OSError as err:
        print(f"pocket-hub: cannot listen on 127.0.0.1:{args.port}: {err.strerror or err}", file=sys.stderr)
        print("pocket-hub: try another port, for example --port 0", file=sys.stderr)
        return 2
    print(f"Pocket Hub {__version__} (simulated devices; hardware actions disabled)")
    print(f"Real USB ports: {USB_WORDS[usb.state]}")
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
