"""A read-only list of the serial ports Windows knows, with their USB vendor and product ids.

How it reads, and all it reads:

1. ``HKLM\\HARDWARE\\DEVICEMAP\\SERIALCOMM``: the COM ports that exist right now, each with the
   name of its driver's device (``\\Device\\USBSER000``, ``\\Device\\BthModem0``, ``\\Device\\Serial0``),
   which tells a Bluetooth link or a built-in port from the rest.
2. ``HKLM\\SYSTEM\\CurrentControlSet\\Enum\\USB\\VID_xxxx&PID_yyyy[&MI_nn]\\<instance>\\Device
   Parameters``, value ``PortName``: which USB vendor and product ids gave each COM port.

Nothing else. No port is opened, so nothing is sent to a device, no device is reset, and the
firmware, the mode (running or download) and whether another program holds the port stay unknown.
The registry is opened for reading only; this module has no way to write it (a test checks).

Privacy: an instance name under ``Enum\\USB`` may be the device's USB serial number, which for an
ESP32-S3 is its MAC address. Instance names are read to walk the registry and never leave
``_ports_by_name``: they are not returned, kept, shown or logged.

Identification is careful on purpose. ``303A:1001`` is the built-in USB unit of the ESP32-S3, and
also of other Espressif chips (C3, C6, H2...). The Xteink X4 Pro uses it, but so does any board
built on those chips. So the best this list can say is « possibly an X4 Pro », never « an X4 Pro ».
"""

from __future__ import annotations

import re
import sys
import threading
import time
from collections.abc import Callable
from dataclasses import dataclass
from typing import Literal, Protocol

SERIALCOMM = r"HARDWARE\DEVICEMAP\SERIALCOMM"
ENUM_USB = r"SYSTEM\CurrentControlSet\Enum\USB"
# Limits, so an unusual registry cannot make one listing slow.
MAX_HARDWARE_KEYS = 1024
MAX_INSTANCES = 64
MAX_PORTS = 64

Identification = Literal[
    "possible_x4pro", "espressif_other", "serial_adapter", "other_usb", "bluetooth", "builtin", "unknown"
]

ESPRESSIF_VID = "303A"
ESPRESSIF_USB_JTAG_PID = "1001"
# Common USB-to-serial bridges. The X4 Pro has none: its chip speaks USB itself.
SERIAL_ADAPTERS = {
    ("1A86", "7523"),  # WCH CH340
    ("1A86", "55D4"),  # WCH CH9102
    ("10C4", "EA60"),  # Silicon Labs CP210x
    ("0403", "6001"),  # FTDI FT232R
    ("0403", "6010"),  # FTDI FT2232
    ("0403", "6015"),  # FTDI FT-X
}

_PORT = re.compile(r"^COM([1-9][0-9]{0,2})$")
_HARDWARE = re.compile(r"^VID_([0-9A-F]{4})&PID_([0-9A-F]{4})(?:&MI_[0-9A-F]{2})?$", re.IGNORECASE)


class Registry(Protocol):
    """The three reads the listing needs, under HKEY_LOCAL_MACHINE. Each raises OSError when the key
    or value does not exist or cannot be read."""

    def values(self, path: str) -> list[tuple[str, object]]: ...

    def subkeys(self, path: str) -> list[str]: ...

    def value(self, path: str, name: str) -> object: ...


@dataclass(frozen=True)
class UsbPort:
    """One serial port as Windows lists it. Holds no serial number and no instance name."""

    port: str
    vid: str
    pid: str
    identification: Identification

    @property
    def id(self) -> str:
        """A name local to this computer, from the port: « usb-com5 »."""
        return f"usb-{self.port.lower()}"

    def to_json(self) -> dict[str, str]:
        return {
            "id": self.id,
            "port": self.port,
            "vid": self.vid,
            "pid": self.pid,
            "identification": self.identification,
            "source": "usb-readonly",
            "simulated": "no",
            "firmware": "not read",
            "mode": "not read",
        }


def identify(vid: str, pid: str, driver: str = "") -> Identification:
    if not vid:
        kind = driver.rsplit("\\", 1)[-1].rstrip("0123456789").lower()
        if kind == "bthmodem":
            return "bluetooth"
        if kind == "serial":
            return "builtin"
        return "unknown"
    if vid == ESPRESSIF_VID:
        return "possible_x4pro" if pid == ESPRESSIF_USB_JTAG_PID else "espressif_other"
    if (vid, pid) in SERIAL_ADAPTERS:
        return "serial_adapter"
    return "other_usb"


def _port_number(port: str) -> int:
    match = _PORT.match(port)
    return int(match.group(1)) if match else 0


def _present_ports(registry: Registry) -> dict[str, str]:
    """COM port -> the name of its driver's device."""
    try:
        entries = registry.values(SERIALCOMM)
    except OSError:
        return {}  # no serial port at all: Windows removes the key
    ports = {}
    for name, data in entries:
        if isinstance(data, str) and _PORT.match(data.strip().upper()):
            ports[data.strip().upper()] = name
    return ports


def _ports_by_name(registry: Registry, present: dict[str, str]) -> dict[str, set[tuple[str, str]]]:
    """COM port -> the (vid, pid) pairs whose device says it is that port."""
    found: dict[str, set[tuple[str, str]]] = {}
    try:
        hardware_keys = registry.subkeys(ENUM_USB)[:MAX_HARDWARE_KEYS]
    except OSError:
        return found
    for hardware in hardware_keys:
        match = _HARDWARE.match(hardware)
        if not match:
            continue
        pair = (match.group(1).upper(), match.group(2).upper())
        try:
            instances = registry.subkeys(f"{ENUM_USB}\\{hardware}")[:MAX_INSTANCES]
        except OSError:
            continue
        for instance in instances:
            try:
                name = registry.value(f"{ENUM_USB}\\{hardware}\\{instance}\\Device Parameters", "PortName")
            except OSError:
                continue
            if isinstance(name, str) and name.strip().upper() in present:
                found.setdefault(name.strip().upper(), set()).add(pair)
    return found


def list_ports(registry: Registry) -> tuple[UsbPort, ...]:
    """Every COM port that exists now, with its USB ids when the registry ties it to exactly one pair.

    A port that no USB entry names (a built-in port, a Bluetooth link, a driver that keeps its ports
    elsewhere) and a port that two different pairs name (an old entry left behind) carry no ids:
    the Hub then says it does not know, rather than guess."""
    present = _present_ports(registry)
    owners = _ports_by_name(registry, present)
    ports = []
    for port in sorted(present, key=_port_number)[:MAX_PORTS]:
        pairs = owners.get(port, set())
        vid, pid = next(iter(pairs)) if len(pairs) == 1 else ("", "")
        ident = identify(vid, pid, present[port] if not pairs else "")
        ports.append(UsbPort(port=port, vid=vid, pid=pid, identification=ident))
    return tuple(ports)


if sys.platform == "win32":
    import winreg

    class WindowsRegistry:
        """HKEY_LOCAL_MACHINE, opened with KEY_READ and nothing more."""

        def _open(self, path: str) -> winreg.HKEYType:
            return winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, path, 0, winreg.KEY_READ)

        def values(self, path: str) -> list[tuple[str, object]]:
            out: list[tuple[str, object]] = []
            with self._open(path) as key:
                for index in range(MAX_HARDWARE_KEYS):
                    try:
                        name, data, _kind = winreg.EnumValue(key, index)
                    except OSError:
                        break
                    out.append((name, data))
            return out

        def subkeys(self, path: str) -> list[str]:
            out: list[str] = []
            with self._open(path) as key:
                for index in range(MAX_HARDWARE_KEYS):
                    try:
                        out.append(winreg.EnumKey(key, index))
                    except OSError:
                        break
            return out

        def value(self, path: str, name: str) -> object:
            with self._open(path) as key:
                data, _kind = winreg.QueryValueEx(key, name)
            return data


UsbState = Literal["read-only", "unsupported", "off"]


class UsbLister:
    """Lists on demand, one listing at a time. Keeps only the last result, for the page."""

    def __init__(self, registry: Registry | None, clock: Callable[[], float] = time.time) -> None:
        self._registry = registry
        self._clock = clock
        self._lock = threading.Lock()
        self._off = False

    @classmethod
    def for_this_computer(cls, enabled: bool = True) -> UsbLister:
        registry: Registry | None = None
        if sys.platform == "win32":
            registry = WindowsRegistry()
        lister = cls(registry)
        lister._off = not enabled
        return lister

    @property
    def state(self) -> UsbState:
        if self._off:
            return "off"
        return "read-only" if self._registry is not None else "unsupported"

    def listing(self) -> dict[str, object]:
        state = self.state
        if self._registry is None or state != "read-only":
            return {"state": state, "ports": [], "listed_at": None}
        with self._lock:
            try:
                ports = list_ports(self._registry)
            except OSError:
                return {"state": state, "ports": [], "listed_at": None, "error": "registry_unreadable"}
            return {"state": state, "ports": [p.to_json() for p in ports], "listed_at": int(self._clock())}
