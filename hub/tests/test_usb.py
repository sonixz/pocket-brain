"""The read-only USB list, against a made-up registry: no device and no Windows needed.

One test at the end reads the real registry of the machine it runs on, on Windows only (the CI's
windows-2025 runner and the owner's computer). It reads; it opens no port.
"""

from __future__ import annotations

import http.client
import json
import sys
import threading
import unittest

from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import OperationRequest, OperationsService, Refused
from pocket_hub.server import HOST, HubHandler, HubServer
from pocket_hub.usb import ENUM_USB, SERIALCOMM, UsbLister, identify, list_ports

# Made-up instance names. On a real computer the first is the reader's USB serial number (for an
# ESP32-S3, its MAC address) and the second an interface instance. They are written so that they
# cannot be mistaken for real ones (and the repository's public-safety scan stays quiet); none may
# ever come out of the listing.
FAKE_MAC_SERIAL = "FAKE-USB-SERIAL-OF-THE-READER"
FAKE_INSTANCE = "7&FAKEINSTANCE&0&0000"
SECRETS = (FAKE_MAC_SERIAL, FAKE_INSTANCE, "FAKE-USB-SERIAL", "FAKEINSTANCE")


class FakeRegistry:
    """HKLM as a dict: key path -> {"values": {name: data}, "subkeys": [names]}."""

    def __init__(self, keys: dict[str, dict[str, object]]) -> None:
        self.keys = keys
        self.reads: list[str] = []

    def _key(self, path: str) -> dict[str, object]:
        self.reads.append(path)
        if path not in self.keys:
            raise FileNotFoundError(path)
        return self.keys[path]

    def values(self, path: str) -> list[tuple[str, object]]:
        values = self._key(path).get("values", {})
        assert isinstance(values, dict)
        return list(values.items())

    def subkeys(self, path: str) -> list[str]:
        subkeys = self._key(path).get("subkeys", [])
        assert isinstance(subkeys, list)
        return list(subkeys)

    def value(self, path: str, name: str) -> object:
        values = self._key(path).get("values", {})
        assert isinstance(values, dict)
        if name not in values:
            raise FileNotFoundError(f"{path}\\{name}")
        return values[name]


def registry(serialcomm: dict[str, str], usb: dict[str, dict[str, object]]) -> FakeRegistry:
    """`usb`: hardware key -> {instance: PortName or None (no Device Parameters)}."""
    keys: dict[str, dict[str, object]] = {ENUM_USB: {"subkeys": list(usb)}}
    if serialcomm:
        keys[SERIALCOMM] = {"values": dict(serialcomm)}
    for hardware, instances in usb.items():
        keys[f"{ENUM_USB}\\{hardware}"] = {"subkeys": list(instances)}
        for instance, port in instances.items():
            if port is not None:
                keys[f"{ENUM_USB}\\{hardware}\\{instance}\\Device Parameters"] = {
                    "values": {"PortName": port}
                }
    return FakeRegistry(keys)


# What Windows shows with an X4 Pro plugged in: the ESP32-S3's USB unit is a composite device;
# its serial interface (MI_00) carries the COM port, its parent carries the serial number.
X4PRO_PLUGGED = registry(
    {r"\Device\USBSER000": "COM5"},
    {
        "VID_303A&PID_1001": {FAKE_MAC_SERIAL: None},
        "VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM5"},
        "VID_046D&PID_C52B": {"5&ABC&0&1": None},  # a mouse receiver: no port
    },
)


class IdentifyTests(unittest.TestCase):
    def test_careful_names(self) -> None:
        self.assertEqual(identify("303A", "1001"), "possible_x4pro")
        self.assertEqual(identify("303A", "0002"), "espressif_other")
        self.assertEqual(identify("1A86", "7523"), "serial_adapter")
        self.assertEqual(identify("10C4", "EA60"), "serial_adapter")
        self.assertEqual(identify("2341", "0043"), "other_usb")
        self.assertEqual(identify("", ""), "unknown")
        self.assertEqual(identify("", "", r"\Device\BthModem3"), "bluetooth")
        self.assertEqual(identify("", "", r"\Device\Serial0"), "builtin")
        self.assertEqual(identify("", "", r"\Device\USBSER000"), "unknown")
        self.assertEqual(identify("303A", "1001", r"\Device\BthModem3"), "possible_x4pro")

    def test_never_more_sure_than_possible(self) -> None:
        names = {identify(v, p) for v in ("303A", "1A86", "", "FFFF") for p in ("1001", "7523", "", "0000")}
        self.assertNotIn("x4pro", names)
        self.assertTrue(all("x4pro" not in n or n.startswith("possible") for n in names))


class ListPortsTests(unittest.TestCase):
    def test_x4pro_plugged(self) -> None:
        ports = list_ports(X4PRO_PLUGGED)
        self.assertEqual(
            [p.to_json() for p in ports],
            [
                {
                    "id": "usb-com5",
                    "port": "COM5",
                    "vid": "303A",
                    "pid": "1001",
                    "identification": "possible_x4pro",
                    "source": "usb-readonly",
                    "simulated": "no",
                    "firmware": "not read",
                    "mode": "not read",
                }
            ],
        )

    def test_no_serial_number_or_instance_name_comes_out(self) -> None:
        lister = UsbLister(X4PRO_PLUGGED, clock=lambda: 1_800_000_000.0)
        text = json.dumps(lister.listing())
        for secret in SECRETS:
            self.assertNotIn(secret, text)
            self.assertNotIn(secret.lower(), text.lower())
        # The walk did read them (that is how the registry is laid out), and kept none.
        self.assertTrue(any(FAKE_INSTANCE in path for path in X4PRO_PLUGGED.reads))
        self.assertFalse(any(isinstance(v, str) and FAKE_INSTANCE in v for v in vars(lister).values()))

    def test_nothing_plugged_the_key_is_missing(self) -> None:
        self.assertEqual(list_ports(registry({}, {"VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM5"}})), ())

    def test_an_old_entry_for_a_port_that_is_gone_is_not_listed(self) -> None:
        reg = registry(
            {r"\Device\Serial0": "COM1"},
            {"VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM5"}},
        )
        ports = list_ports(reg)
        self.assertEqual([(p.port, p.vid, p.identification) for p in ports], [("COM1", "", "builtin")])

    def test_two_pairs_claim_one_port_the_hub_does_not_guess(self) -> None:
        reg = registry(
            {r"\Device\USBSER000": "COM7"},
            {
                "VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM7"},
                "VID_1A86&PID_7523": {"5&1&0&2": "COM7"},
            },
        )
        (port,) = list_ports(reg)
        self.assertEqual((port.port, port.vid, port.pid, port.identification), ("COM7", "", "", "unknown"))

    def test_the_owners_computer_without_the_reader(self) -> None:
        """The layout read on the owner's Windows on 2026-12-17 (names only): a built-in port, four
        Bluetooth links, and the reader's old entry for COM7, which is not plugged in."""
        reg = registry(
            {
                r"\Device\Serial0": "COM1",
                r"\Device\BthModem0": "COM3",
                r"\Device\BthModem1": "COM4",
                r"\Device\BthModem2": "COM5",
                r"\Device\BthModem3": "COM6",
            },
            {
                "VID_303A&PID_1001": {FAKE_MAC_SERIAL: None},
                "VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM7"},
            },
        )
        self.assertEqual(
            [(p.port, p.identification) for p in list_ports(reg)],
            [
                ("COM1", "builtin"),
                ("COM3", "bluetooth"),
                ("COM4", "bluetooth"),
                ("COM5", "bluetooth"),
                ("COM6", "bluetooth"),
            ],
        )

    def test_several_ports_in_number_order_and_odd_values_ignored(self) -> None:
        reg = registry(
            {
                r"\Device\USBSER001": "COM12",
                r"\Device\USBSER000": "com3",
                r"\Device\Weird": "LPT1",
                r"\Device\Bad": "COM0",
                r"\Device\Long": "COM12345",
            },
            {
                "VID_1a86&PID_7523": {"5&1&0&2": "COM3"},
                "VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM12"},
                "ROOT_HUB30": {"4&1&0": "COM3"},
                "VID_303A&PID_1001&MI_02": {"x": 5},
            },
        )
        ports = list_ports(reg)
        self.assertEqual(
            [(p.port, p.vid, p.pid, p.identification) for p in ports],
            [("COM3", "1A86", "7523", "serial_adapter"), ("COM12", "303A", "1001", "possible_x4pro")],
        )

    def test_an_unreadable_branch_is_skipped(self) -> None:
        reg = registry({r"\Device\USBSER000": "COM5"}, {"VID_303A&PID_1001&MI_00": {FAKE_INSTANCE: "COM5"}})
        del reg.keys[f"{ENUM_USB}\\VID_303A&PID_1001&MI_00"]
        (port,) = list_ports(reg)
        self.assertEqual(port.identification, "unknown")


class ListerTests(unittest.TestCase):
    def test_states(self) -> None:
        self.assertEqual(UsbLister(None).state, "unsupported")
        self.assertEqual(UsbLister(None).listing(), {"state": "unsupported", "ports": [], "listed_at": None})
        self.assertEqual(UsbLister(X4PRO_PLUGGED).state, "read-only")
        off = UsbLister.for_this_computer(enabled=False)
        self.assertEqual(off.state, "off")
        self.assertEqual(off.listing()["ports"], [])

    def test_this_computer(self) -> None:
        lister = UsbLister.for_this_computer()
        self.assertEqual(lister.state, "read-only" if sys.platform == "win32" else "unsupported")

    def test_registry_failure_is_a_state_not_a_crash(self) -> None:
        class Broken(FakeRegistry):
            def values(self, path: str) -> list[tuple[str, object]]:
                raise PermissionError(path)

        listing = UsbLister(Broken({})).listing()
        self.assertEqual(listing["ports"], [])

    def test_a_real_port_can_never_be_planned(self) -> None:
        """Plans look only at the simulated bench: a listed port is not a device to them."""
        source = SimulatedSource("x4pro")
        ops = OperationsService(source=source)
        port = list_ports(X4PRO_PLUGGED)[0]
        with self.assertRaises(Refused) as caught:
            ops.plan(OperationRequest.from_json({"kind": "backup", "device_id": port.id}))
        self.assertEqual(caught.exception.code, "no_device")


class ServerUsbTests(unittest.TestCase):
    """GET /api/usb through real HTTP, with the made-up registry."""

    def setUp(self) -> None:
        HubHandler.quiet = True
        source = SimulatedSource("x4pro")
        self.server = HubServer(0, source, OperationsService(source=source), UsbLister(X4PRO_PLUGGED))
        thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def get(self, path: str, *, auth: bool = True) -> tuple[int, dict[str, object]]:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        headers = {"Host": f"{HOST}:{self.server.port}"}
        if auth:
            headers["Cookie"] = f"pocket_hub={self.server.token}"
        conn.request("GET", path, headers=headers)
        res = conn.getresponse()
        body = json.loads(res.read())
        conn.close()
        return res.status, body

    def test_needs_the_key(self) -> None:
        self.assertEqual(self.get("/api/usb", auth=False)[0], 401)

    def test_lists_apart_from_the_bench(self) -> None:
        status, body = self.get("/api/usb")
        self.assertEqual(status, 200)
        self.assertEqual(body["state"], "read-only")
        ports = body["ports"]
        assert isinstance(ports, list)
        self.assertEqual([p["port"] for p in ports], ["COM5"])
        # The bench is unchanged: the real port is not one of its devices.
        _, devices = self.get("/api/devices")
        listed = devices["devices"]
        assert isinstance(listed, list)
        self.assertEqual([d["id"] for d in listed], ["sim-x4pro-1"])
        _, state = self.get("/api/status")
        self.assertEqual(state["usb_listing"], "read-only")
        self.assertEqual(state["device_source"], "simulated")
        self.assertEqual(state["hardware_actions"], "disabled")

    def test_post_cannot_reach_it(self) -> None:
        conn = http.client.HTTPConnection(HOST, self.server.port, timeout=5)
        origin = f"http://{HOST}:{self.server.port}"
        conn.request(
            "POST",
            "/api/usb",
            body=b"{}",
            headers={
                "Host": f"{HOST}:{self.server.port}",
                "Origin": origin,
                "Cookie": f"pocket_hub={self.server.token}",
                "Content-Type": "application/json",
            },
        )
        self.assertEqual(conn.getresponse().status, 404)
        conn.close()


@unittest.skipUnless(sys.platform == "win32", "reads the Windows registry")
class RealRegistryTests(unittest.TestCase):
    def test_lists_without_error_and_without_identifiers(self) -> None:
        listing = UsbLister.for_this_computer().listing()
        self.assertEqual(listing["state"], "read-only")
        self.assertNotIn("error", listing)
        ports = listing["ports"]
        assert isinstance(ports, list)
        for port in ports:
            self.assertEqual(
                sorted(port),
                sorted(
                    ["id", "port", "vid", "pid", "identification", "source", "simulated", "firmware", "mode"]
                ),
            )
            self.assertRegex(port["port"], r"^COM[0-9]+$")
        # Shown in the test log on purpose: ports and ids only, which carry no serial number.
        print(f"\nreal registry: {[(p['port'], p['vid'], p['pid'], p['identification']) for p in ports]}")


if __name__ == "__main__":
    unittest.main()
