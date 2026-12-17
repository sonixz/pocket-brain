"""Device sources. In this version the only source is a simulation.

A real source (read-only USB enumeration) comes in a later loop and must keep
the same shape: it lists devices, it never opens a port.
"""

from __future__ import annotations

import threading
from dataclasses import asdict, dataclass
from typing import Literal

Mode = Literal["app", "download", "busy"]

# Espressif's public USB vendor id and the generic id of the ESP32-S3 built-in
# USB serial/JTAG unit. Not device identifiers: every ESP32-S3 reports them.
ESPRESSIF_VID = "303A"
ESP32S3_USB_JTAG_PID = "1001"


@dataclass(frozen=True)
class Device:
    """One device as the Hub shows it. `id` is local to the Hub, never a serial number."""

    id: str
    label: str
    chip: str
    flash_size: str
    mode: Mode
    port: str
    vid: str
    pid: str
    firmware: str

    @property
    def status(self) -> str:
        if self.mode == "app":
            return "Running its firmware"
        if self.mode == "download":
            return "In download mode (waiting for a flasher)"
        return "Port held by another program"

    def to_json(self) -> dict[str, str]:
        data = asdict(self)
        data["status"] = self.status
        data["simulated"] = "yes"
        return data


def _x4pro(index: int, mode: Mode, firmware: str) -> Device:
    return Device(
        id=f"sim-x4pro-{index}",
        label=f"Xteink X4 Pro (simulated #{index})",
        chip="ESP32-S3",
        flash_size="16MB",
        mode=mode,
        port=f"SIM{index}",
        vid=ESPRESSIF_VID,
        pid=ESP32S3_USB_JTAG_PID,
        firmware=firmware if mode == "app" else "unknown",
    )


SCENARIOS: dict[str, tuple[str, tuple[Device, ...]]] = {
    "none": ("No device connected", ()),
    "x4pro": ("One X4 Pro running RC5", (_x4pro(1, "app", "Pocket Brain RC5 (0.6.0)"),)),
    "download": ("One X4 Pro in download mode", (_x4pro(1, "download", ""),)),
    "two": (
        "Two X4 Pro, one running, one in download mode",
        (_x4pro(1, "app", "Pocket Brain RC5 (0.6.0)"), _x4pro(2, "download", "")),
    ),
    "busy": ("One X4 Pro whose port another program holds", (_x4pro(1, "busy", ""),)),
}

DEFAULT_SCENARIO = "x4pro"


class SimulatedSource:
    """Devices from a named scenario. Thread-safe: the server is threaded."""

    def __init__(self, scenario: str = DEFAULT_SCENARIO) -> None:
        self._lock = threading.Lock()
        self._scenario = DEFAULT_SCENARIO
        self.set_scenario(scenario)

    @property
    def scenario(self) -> str:
        with self._lock:
            return self._scenario

    def set_scenario(self, name: str) -> None:
        if name not in SCENARIOS:
            raise ValueError(f"unknown scenario: {name!r}")
        with self._lock:
            self._scenario = name

    def devices(self) -> tuple[Device, ...]:
        with self._lock:
            return SCENARIOS[self._scenario][1]

    def find(self, device_id: str) -> Device | None:
        return next((d for d in self.devices() if d.id == device_id), None)

    @staticmethod
    def scenarios() -> list[dict[str, str]]:
        return [{"name": name, "description": desc} for name, (desc, _) in SCENARIOS.items()]
