<#
.SYNOPSIS
  Read-only pre-flash check on Windows for the Pocket Brain X4 Pro release candidate.

.DESCRIPTION
  Reports, without touching the device:
    - PowerShell and Python versions, and whether esptool is installed (and its version);
    - the COM port of the Espressif USB-Serial/JTAG device (VID 303A), from the PnP database;
    - whether usbipd-win shares or attaches the device to WSL;
    - the size and SHA-256 of each backup file and of the release candidate files;
    - whether the backup folder can be read by other local accounts.

  It never opens a COM port, never runs esptool against the device, never resets it
  and needs no administrator rights. The USB serial number and instance paths are not
  printed. Backup hashes are printed for the owner's own comparison: do not publish them.

.NOTES
  Run it from the repository on a local disk (here C:). The RemoteSigned execution policy then
  allows it; no execution-policy bypass is needed. Run from a \\wsl.localhost path, it is blocked.

.EXAMPLE
  powershell -NoProfile -File tools\windows-preflash-check.ps1 `
    -BackupDir C:\Backup -ReleaseDir build\release\pocket-brain-x4pro-rc1
#>
[CmdletBinding()]
param(
  [string]$BackupDir = 'C:\Backup',
  [string]$ReleaseDir = ''
)
if (-not $ReleaseDir) {
  $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
  $ReleaseDir = Join-Path $scriptDir '..\build\release\pocket-brain-x4pro-rc1'
}
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Continue'

function Section([string]$Title) { Write-Output ''; Write-Output "== $Title" }

Section 'Tools'
Write-Output "PowerShell: $($PSVersionTable.PSVersion)"
$python = Get-Command python -ErrorAction SilentlyContinue
if ($python) {
  Write-Output "python: $(& python --version 2>&1) ($($python.Source))"
  $esptoolVersion = & python -c "import importlib.metadata as m; print(m.version('esptool'))" 2>$null
  if ($LASTEXITCODE -eq 0 -and $esptoolVersion) { Write-Output "esptool (python module): $esptoolVersion" }
  else { Write-Output 'esptool (python module): NOT installed' }
} else {
  Write-Output 'python: NOT found'
}
foreach ($name in 'esptool', 'esptool.exe', 'esptool.py') {
  $cmd = Get-Command $name -ErrorAction SilentlyContinue
  if ($cmd) { Write-Output "$name on PATH: $($cmd.Source)" }
}

Section 'Device (PnP database only; no port is opened)'
$ports = @(Get-PnpDevice -PresentOnly -Class Ports -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_303A' })
$attached = $false
$usbipdCmd = Get-Command usbipd -ErrorAction SilentlyContinue
if ($usbipdCmd) { $attached = [bool](& usbipd list 2>$null | Select-String -Pattern '303a:1001.*Attached') }
if ($ports.Count -eq 0 -and $attached) {
  Write-Output 'No Espressif serial port on Windows: the X4 Pro is attached to WSL by usbipd (it appears there as /dev/ttyACM0).'
} elseif ($ports.Count -eq 0) {
  Write-Output 'No Espressif (VID 303A) serial port present: plug the X4 Pro with a data cable and wake it.'
} else {
  foreach ($p in $ports) {
    $productId = if ($p.InstanceId -match 'PID_([0-9A-F]{4})') { $Matches[1] } else { '?' }
    Write-Output "$($p.Status)  $($p.FriendlyName)  VID:PID 303A:$productId"
  }
}
$usbipd = Get-Command usbipd -ErrorAction SilentlyContinue
if ($usbipd) {
  $line = (& usbipd list 2>$null | Select-String -Pattern '303a:1001' | Select-Object -First 1)
  if ($line) { Write-Output "usbipd: $(($line.ToString() -split '\s{2,}')[-1].Trim())  (Attached = WSL owns the port; detach before using it from Windows)" }
  else { Write-Output 'usbipd: device not listed' }
}

Section 'Backups'
if (Test-Path $BackupDir) {
  Get-ChildItem -Path $BackupDir -Filter *.bin -File | ForEach-Object {
    $h = (Get-FileHash -Algorithm SHA256 -Path $_.FullName).Hash
    $ok = if ($_.Length -eq 16777216) { '16 MiB' } else { 'NOT 16 MiB' }
    Write-Output ("{0,-22} {1,10} bytes ({2})  {3}" -f $_.Name, $_.Length, $ok, $h)
  }
  Write-Output 'Hashes above are private: compare them, never publish them.'
  $wide = (Get-Acl $BackupDir).Access | Where-Object {
    $_.AccessControlType -eq 'Allow' -and $_.IdentityReference -match 'Authenticated Users|\\Users$|Everyone'
  }
  if ($wide) { Write-Output "WARNING: $BackupDir is readable by other local accounts ($(@($wide.IdentityReference | Select-Object -Unique) -join ', ')). The dumps hold Wi-Fi and Bluetooth secrets." }
  else { Write-Output "$BackupDir is not shared with other local accounts." }
} else {
  Write-Output "Backup folder not found: $BackupDir"
}

Section 'Release candidate'
if (Test-Path (Join-Path $ReleaseDir 'SHA256SUMS')) {
  $bad = 0
  Get-Content (Join-Path $ReleaseDir 'SHA256SUMS') | ForEach-Object {
    $expected, $file = $_ -split '\s+', 2
    $path = Join-Path $ReleaseDir $file.Trim()
    if (Test-Path $path) {
      $actual = (Get-FileHash -Algorithm SHA256 -Path $path).Hash.ToLower()
      $state = if ($actual -eq $expected.ToLower()) { 'OK' } else { $bad++; 'MISMATCH' }
      Write-Output ("{0,-45} {1}" -f $file.Trim(), $state)
    } else { $bad++; Write-Output "$($file.Trim()) MISSING" }
  }
  if ($bad -eq 0) { Write-Output 'All release files match SHA256SUMS.' }
} else {
  Write-Output "No SHA256SUMS in $ReleaseDir"
}
Write-Output ''
Write-Output 'Nothing was written, erased or reset. No COM port was opened.'
