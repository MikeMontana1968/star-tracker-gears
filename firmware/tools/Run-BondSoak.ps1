# How long does the camera keep the tracker's Bluetooth bond? (tools\usb_bridge.py must be running)
#
# Dec 2 2026: a HERO5 on wall power, untouched, refused the bond (rc=7) under 3 h after
# the last contact, then went silent on BLE. Run this right after `cam_pair` to measure
# the lifetime on any camera (first: the HERO6).
#
# Each probe is the tracker's own `discover`: BLE AP-on with the stored bond, join the
# camera's Wi-Fi, two status reads, the settings dump -- the same path a night's wake
# takes. The gaps grow (each one is measured from the previous probe), because frequent
# contact might itself keep a bond alive and hide the problem:
#   10, 20, 40 min, 1, 1.5, 2, 3, 4, 6, 8, 12 h   (~38 h in all)
# Stops when the bond is lost (BLE fails twice in a row, 5 min apart) or the gaps run out.
# Between probes the tracker is left alone (CONFIG_AP times out to IDLE as usual). A
# scheduled night in progress is waited out, never interrupted.
#   .\Run-BondSoak.ps1 [-GapsMin 10,20,40,...] [-Out <dir>]
# Create the STOP file in the output folder to end it after the current wait.
param([double[]]$GapsMin = @(10, 20, 40, 60, 90, 120, 180, 240, 360, 480, 720),
      [string]$Out = (Join-Path $PSScriptRoot "..\..\docs\calibration\camera"),
      [string]$Base = "http://127.0.0.1:8780")
$ErrorActionPreference = "Stop"
Add-Type -Namespace Win32 -Name Power -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'
[Win32.Power]::SetThreadExecutionState([uint32]"0x80000001") | Out-Null   # no idle sleep while this runs
New-Item -ItemType Directory -Force $Out | Out-Null
$stamp = Get-Date -Format "yyyy-MM-dd_HHmm"
$csv = Join-Path $Out "bond_soak_$stamp.csv"
$log = Join-Path $Out "bond_soak_$stamp.log"
$stop = Join-Path $Out "STOP"
Remove-Item $stop -ErrorAction SilentlyContinue
"time,since_start_min,gap_min,result,ble_ok,ble_fail,ble_error,cam_error,model,battery_pct" | Out-File $csv -Encoding utf8
$t0 = Get-Date

function Write-Log([string]$m) {
  $line = "{0:yyyy-MM-dd HH:mm:ss}  {1}" -f (Get-Date), $m
  $line | Out-File $log -Append -Encoding utf8
  Write-Output $line
}
function Get-Status {
  try { return Invoke-RestMethod "$Base/api/status" -TimeoutSec 10 } catch { return $null }
}
function Wait-ConfigAp {
  # a night in progress is never interrupted: wait it out (up to 16 h)
  $until = (Get-Date).AddHours(16)
  while ($true) {
    $s = Get-Status
    if ($s -and $s.state -eq 'CONFIG_AP') { return $s }
    if ((Get-Date) -gt $until) { throw "the tracker never got back to CONFIG_AP" }
    if ($s -and $s.state -notin @('IDLE', 'HOME', 'BOOT', 'LOCATE', 'FAULT')) {
      Write-Log "tracker busy ($($s.state)): waiting"; Start-Sleep 300; continue
    }
    if ($s) {
      Invoke-WebRequest "$Base/bridge/console" -Method POST -Body '{"line":"A"}' -UseBasicParsing -TimeoutSec 20 | Out-Null
    }
    $t = (Get-Date).AddMinutes(3)
    do { Start-Sleep 5; $s = Get-Status } until (($s -and $s.state -eq 'CONFIG_AP') -or (Get-Date) -gt $t)
    if ($s -and $s.state -eq 'CONFIG_AP') { return $s }
    Write-Log "no CONFIG_AP yet (bridge down or still booting): retrying in 1 min"; Start-Sleep 60
  }
}
function Invoke-Probe([double]$gap) {
  $s = Wait-ConfigAp
  $ok0 = [int]$s.camera.ble.ap_on_ok; $fail0 = [int]$s.camera.ble.ap_on_fail
  $r = Invoke-RestMethod "$Base/api/command" -Method POST -ContentType application/json -Body '{"cmd":"discover"}' -TimeoutSec 20
  if (-not $r.ok) { Write-Log "discover refused: $($r.msg)"; return $null }
  $t = (Get-Date).AddMinutes(5)
  do { Start-Sleep 5; $s = Get-Status } until (($s -and $s.camera_discover -in @('ok', 'failed')) -or (Get-Date) -gt $t)
  if (-not $s) { Write-Log "no status after the probe"; return $null }
  $c = $s.camera
  $p = [pscustomobject]@{
    result = $s.camera_discover
    ble_ok = [int]$c.ble.ap_on_ok - $ok0; ble_fail = [int]$c.ble.ap_on_fail - $fail0
    ble_error = $c.ble.last_error; cam_error = $c.last_error; battery = $c.battery_pct
    model = ""
  }
  try { $p.model = (Invoke-RestMethod "$Base/api/camera/dump" -TimeoutSec 10).model } catch {}
  $since = [math]::Round(((Get-Date) - $t0).TotalMinutes, 1)
  ('{0:yyyy-MM-dd HH:mm:ss},{1},{2},{3},{4},{5},"{6}","{7}",{8},{9}' -f (Get-Date), $since, $gap, $p.result,
    $p.ble_ok, $p.ble_fail, $p.ble_error, $p.cam_error, $p.model, $p.battery) | Out-File $csv -Append -Encoding utf8
  Write-Log ("probe after {0} min: {1}  BLE ok {2} / failed {3}  {4}{5}" -f $gap, $p.result, $p.ble_ok, $p.ble_fail,
    $(if ($p.ble_error) { "ble: '$($p.ble_error)' " } else { "" }), $(if ($p.cam_error) { "camera: '$($p.cam_error)'" } else { "" }))
  return $p
}
# BLE lost = no AP-on acknowledged on this probe (the camera never let the bond back in)
function Test-BondLost($p) { return $p -and $p.ble_ok -eq 0 -and $p.ble_fail -gt 0 }

Write-Log "bond soak: gaps $($GapsMin -join ', ') min; output $csv"
$p = Invoke-Probe 0
if (-not $p -or $p.ble_ok -eq 0) {
  Write-Log "the first probe did not reach the camera over BLE: re-pair (cam_pair) and start again"; exit 1
}
foreach ($gap in $GapsMin) {
  $wake = (Get-Date).AddMinutes($gap)
  Write-Log ("next probe at {0:HH:mm} (gap {1} min)" -f $wake, $gap)
  while ((Get-Date) -lt $wake) {
    if (Test-Path $stop) { Write-Log "STOP file: ending"; exit 0 }
    Start-Sleep 30
  }
  $p = Invoke-Probe $gap
  if (Test-BondLost $p) {
    Write-Log "BLE failed: one more try in 5 min"
    Start-Sleep 300
    $p2 = Invoke-Probe 5
    if (Test-BondLost $p2) {
      Write-Log ("BOND LOST: alive after the previous gap, gone after a {0} min gap ({1:N1} h since the start)" -f $gap, ((Get-Date) - $t0).TotalHours)
      exit 2
    }
  }
}
Write-Log ("bond survived every gap ({0:N1} h)" -f ((Get-Date) - $t0).TotalHours)
