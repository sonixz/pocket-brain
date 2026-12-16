# Hardware and environment audit

> Loop 001 audit, updated in Loop 002 · Method: **non-destructive**, read-only · Last reviewed: 2026-12-15
> Nothing was flashed, erased or unlocked. In Loop 002 the owner authorised one read-only security query (which resets the chip into download mode) and a read-only backup attempt; see §0.
> Identifiers that are unique to the owner's device (USB serial number, MAC address, Windows instance paths) are **redacted** from this public file.

Each claim is marked **Established** (with its evidence) or **Hypothesis**.

## 0. Loop 002 update (2026-12-15) — supersedes the hypotheses below

With the owner's specific authorisation for each action, the following was done. Identifiers unique to the device (MAC address, USB serial number) are kept in a private folder outside Git and outside the Brain.

| Question | Answer | Status / evidence |
|---|---|---|
| Device model | **Xteink X4 Pro** | Established: confirmed by the owner |
| Chip | **ESP32-S3** (QFN56), revision v0.2; Wi-Fi, BLE 5, dual core 240 MHz | Established: one authorised `esptool get_security_info` run |
| PSRAM | 8 MB embedded | Established: chip description |
| Flash | 16 MB, quad mode, 3.3 V | Established: `flash_id` |
| Secure Boot | **Disabled** | Established |
| Flash Encryption | **Disabled** (`SPI_BOOT_CRYPT_CNT` 0) | Established |
| eFuse key blocks | All unused | Established |
| USB download mode | Works over the native USB-Serial/JTAG (303A:1001) | Established |
| USB in WSL | usbipd-win installed by the owner, device bound and attached; user in `dialout` | Established |
| Behaviour | The device leaves USB when it sleeps or after a hard reset; the owner must wake it | Established (observed) |
| Full flash read over usbipd | Failed twice with esptool ("Packet content transfer stopped" after a few seconds); stopped without retries, as the owner required | Established |
| Full flash backup | Made by the owner in Chrome/Edge on Windows with the CrossPoint web debug tool ("Back up full flash", Web Serial): 16,777,216 bytes, image header byte `0xE9` present | Established (one read). Checksum kept private |

Nothing was written, erased or unlocked, and no eFuse was changed. Sections 1 to 4 below are the Loop 001 audit, kept for history.

## 1. Summary

| Question | Answer | Status |
|---|---|---|
| Is a device connected to the Windows host? | Yes, an Espressif USB device | Established |
| Chip family | ESP32 with native USB-Serial/JTAG (ESP32-C3, -S3, -C6 or -H2 family) | Established |
| Exact chip | ESP32-C3 | Hypothesis |
| Device model | Xteink X4 or X3 | Hypothesis (owner to confirm from the label or box) |
| Firmware currently on the device | Unknown (stock or third-party) | Unknown |
| Secure boot / flash encryption / USB download lock | Unknown | Unknown, needs an authorised ROM query |
| Visible from WSL | **No** | Established |
| Why not in WSL | usbipd-win is not installed on Windows | Established |

## 2. Evidence

### 2.1 Windows Plug and Play inventory (read-only)

Collected with `Get-PnpDevice -PresentOnly` and `Get-PnpDeviceProperty` (PowerShell, no administrator rights). The same query is in [`tools/windows-usb-inventory.ps1`](../tools/windows-usb-inventory.ps1), which redacts serials.

| Property | Value |
|---|---|
| Vendor ID / Product ID / revision | `303A` / `1001` / `0101` |
| Bus-reported description | `USB JTAG/serial debug unit` |
| Parent driver | `usbccgp` (USB composite device) |
| Interface 0 | CDC serial port, driver `usbser`, a `COMx` port |
| Interface 2 | JTAG, driver `WinUSB` |
| USB serial number | Present. It has the shape of a MAC address. **Redacted.** |
| Status | OK |

**What this proves.** VID `303A` belongs to Espressif Systems. PID `1001` with the description "USB JTAG/serial debug unit" is the **built-in USB-Serial/JTAG controller** of the newer ESP32 chips (C3, S3, C6, H2). It is not a separate USB-to-UART bridge chip (CP210x, CH340). The ROM or the running firmware exposes this interface. *Source: Espressif USB VID/PID allocation and ESP-IDF USB-Serial/JTAG documentation, from memory, not re-verified in this loop.*

**What it does not prove.** It does not say which chip variant, which firmware or which board. The same descriptor appears on every chip of the family.

### 2.2 Why the model is a hypothesis

The CrossPoint Reader README (read on 2026-12-15) lists the **Xteink X4 and X3 as ESP32-C3-based** and the **X4Pro / X4Classic as ESP32-S3-based**. The owner's project notes name an "Xteink" reader without the exact model. ESP32-C3 is therefore the most likely chip. Only the owner (label or box) or an authorised chip query can confirm it.

### 2.3 WSL side

| Check | Result |
|---|---|
| `lsusb` | Not installed (`usbutils` package absent) |
| `/dev/ttyACM*`, `/dev/ttyUSB*` | None |
| `usbipd` on Windows (`where usbipd`) | Not found |
| Kernel | WSL 2, 6.6.x (meets the 5.10.60.1 minimum for USB/IP) |

**Exact blocker:** the device is attached to Windows only. WSL 2 cannot see USB devices unless **usbipd-win** shares them. Installing usbipd-win and binding a device needs administrator rights, so this loop did not do it.

## 3. Owner action to unblock USB in WSL (not executed)

Run these on Windows. Source: [Microsoft Learn, Connect USB devices](https://learn.microsoft.com/en-us/windows/wsl/connect-usb).

```powershell
# 1. Install usbipd-win (one time, interactive installer)
winget install --interactive --exact dorssel.usbipd-win

# 2. In PowerShell "Run as administrator": find the BUSID of the device whose
#    VID:PID is 303a:1001 ("USB Serial Device" / "USB JTAG/serial debug unit")
usbipd list

# 3. Still as administrator: share it (one time per device; needs admin)
usbipd bind --busid <BUSID>

# 4. Normal PowerShell, with a WSL shell open: attach it to WSL
usbipd attach --wsl --busid <BUSID>
```

Then, in WSL, a **passive** check only (it does not open the port):

```sh
sudo apt install usbutils   # optional, for lsusb (owner's choice: it is a system change)
lsusb | grep -i 303a
ls -l /dev/ttyACM*
```

Notes:
- `usbipd attach` takes the device away from Windows until `usbipd detach --busid <BUSID>` or until you unplug it.
- To use the port as a normal user, you may need to add the user to the `dialout` group or add a udev rule. That is a permission change, so it is left to the owner.
- Attaching through USB/IP re-enumerates the device on the bus. That is not a chip reset, but the firmware will see its USB host change.

## 4. Protections: what is unknown and how to learn it safely

| Protection | Why it matters | How to read it | Risk of the read |
|---|---|---|---|
| Secure boot (v2) | If on, only images signed with the vendor key boot. Our firmware would not run. | `esptool.py get_security_info` or `espefuse.py summary` | Both need the **ROM download mode**, which means a reset into the bootloader. The read itself changes nothing. |
| Flash encryption | If on, a raw flash backup is encrypted and only restorable on the same chip. Writing a plain image could leave the device unbootable. | Same commands | Same |
| USB download disabled (eFuse `DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE` or `DIS_DOWNLOAD_MODE`) | If set, esptool cannot connect over USB at all. Recovery would need UART pins inside the case, or might not be possible. | esptool fails to sync | Same |
| Vendor "USB lock" | CrossPoint warns that some store units are locked and that flashing other firmware "may permanently brick the device". It offers an unlock tool. | Unknown mechanism, not verified | Unlocking is **out of scope** and needs a specific owner decision. |

**Recommended next step (needs the owner's specific authorisation, Loop 002):** with the device attached in WSL, run one read-only query: `esptool.py --chip auto get_security_info`. It resets the chip into download mode, reads the security registers and eFuses, and resets it again. It writes nothing. Its output contains the chip's MAC address and must stay **out of Git and out of the Brain**. Store it in the local backup folder (see [backup-and-recovery.md](backup-and-recovery.md)).

## 5. Host toolchain (WSL)

| Tool | Version | Use |
|---|---|---|
| g++ | 13.3.0 | Host build of the core and tests |
| Python | 3.12.3 | PlatformIO and esptool host |
| PlatformIO Core | 6.2.0 (user venv) | Firmware build |
| clang-format | 19.1.7 (user venv) | Formatting |
| gh | 2.45.0 | GitHub CLI |
| Node.js | 20.20.2 | Future MCP bridge tooling |
| esptool | Not installed | Not needed in Loop 001 (bundled by PlatformIO when building) |
| cmake, cppcheck, gitleaks | Not installed | gitleaks runs in CI |
