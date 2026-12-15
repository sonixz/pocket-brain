<#
.SYNOPSIS
  Read-only inventory of Espressif USB devices on Windows, for Pocket Brain.

.DESCRIPTION
  Lists present Plug and Play devices whose hardware id contains VID_303A (Espressif).
  It only reads the PnP database: it does not open any COM port, does not reset the
  device and needs no administrator rights. Serial numbers and instance paths are
  redacted, so the output can be shared in a public issue. Also reports whether
  usbipd-win is installed (needed to pass the device to WSL).

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\windows-usb-inventory.ps1
#>
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-Prop([string]$InstanceId, [string]$Key) {
  try { (Get-PnpDeviceProperty -InstanceId $InstanceId -KeyName $Key).Data } catch { $null }
}

$devices = @(Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_303A' })
if ($devices.Count -eq 0) {
  Write-Output 'No Espressif (VID 303A) device present. Check the cable carries data and the device is on.'
} else {
  $devices | ForEach-Object {
    $hw = @(Get-Prop $_.InstanceId 'DEVPKEY_Device_HardwareIds')
    $rev = ($hw | Where-Object { $_ -match 'REV_' } | Select-Object -First 1) -replace '.*REV_', '' -replace '&.*', ''
    $productId = if ($_.InstanceId -match 'PID_([0-9A-F]{4})') { $Matches[1] } else { '?' }
    $mi  = if ($_.InstanceId -match '&MI_([0-9A-F]{2})') { $Matches[1] } else { '-' }
    [pscustomobject]@{
      Status      = $_.Status
      Class       = $_.Class
      Name        = $_.FriendlyName
      VidPid      = "303A:$productId"
      Rev         = $rev
      Interface   = $mi
      Driver      = Get-Prop $_.InstanceId 'DEVPKEY_Device_Service'
      BusDesc     = Get-Prop $_.InstanceId 'DEVPKEY_Device_BusReportedDeviceDesc'
      InstanceId  = '<redacted>'
    }
  } | Format-Table -AutoSize | Out-String -Width 200
}

$usbipd = Get-Command usbipd -ErrorAction SilentlyContinue
if ($usbipd) {
  Write-Output "usbipd-win: installed ($($usbipd.Source))"
} else {
  Write-Output 'usbipd-win: NOT installed. To use the device from WSL, see docs/hardware-audit.md section 3.'
}
Write-Output 'Note: COM port names are shown by Windows in Name; the USB serial number is never printed.'
