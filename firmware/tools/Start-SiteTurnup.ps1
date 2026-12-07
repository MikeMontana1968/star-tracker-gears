<#
  Start-SiteTurnup.ps1 -- site turn-up checklist, with the laptop on the tracker's USB.

    .\Start-SiteTurnup.ps1                      # every check, then asks what to do next
    .\Start-SiteTurnup.ps1 -SkipCamera          # no camera on this trip
    .\Start-SiteTurnup.ps1 -Finish Schedule     # no final question: restart for tonight

  In order:
    1  board     find the CH340 port, start (or reuse) the USB bridge, read the status
    2  config    restart into CONFIG_AP if needed (the boot re-seeds the position from the encoder)
    3  arm       magnet, map, arm vs home; offers to drive home if it is off
    4  fault     shows the fault and clears it
    5  driver    TMC2209 answering, no over-temperature / short flags
    6  battery   measured while the motor runs (a 2 deg move out and back home)
    7  rtc       oscillator ran, offset against this PC's clock; offers to set it
    8  gps       powers it, waits for a fix (sats, HDOP, position), powers it off
    9  camera    discover: BLE wake, join its Wi-Fi, read it (battery, card space)
   10  schedule  the next nights on the device
   11  stay-awake / deployment reminders
  Then: [S] restart for tonight's schedule (HOME + LOCATE saves the GPS site and logs the RTC
  offset against GPS), [T] a test track, or [L] leave it in CONFIG_AP.

  Uses only the firmware's existing API (via firmware/tools/usb_bridge.py), so it needs no
  firmware change. Every line also goes to docs/turnup/turnup_<date>.log, and the bridge
  tees the board's console to docs/turnup/bridge_<date>.log.
  PowerShell 5.1; the tracker firmware (esp32-oled), not the bench firmware.
#>
param([string]$Port = "",
      [string]$Bridge = "http://127.0.0.1:8780",
      [switch]$SkipCamera,
      [switch]$SkipGps,
      [switch]$SkipMove,
      [int]$GpsTimeoutS = 240,
      [ValidateSet("Ask", "Schedule", "Test", "Leave")][string]$Finish = "Ask",
      [int]$TestMinutes = 60,
      [string]$TestPreset = "timelapse_20s_1m")
$ErrorActionPreference = "Stop"

# ---- limits (keep in step with firmware/lib/app/Fsm.h) ----------------------------
$BATT_START_V = 11.4      # batt_min_start_v: PREFLIGHT skips the night below this
$BATT_RUN_V   = 10.8      # batt_min_run_v: TRACK safe-stops below this
$HOME_TOL_DEG = 0.25      # home_tol_deg
$RTC_WARN_S   = 2

$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$logDir = Join-Path $repo "docs\turnup"
New-Item -ItemType Directory -Force $logDir | Out-Null
$stamp = "{0:yyyy-MM-dd_HHmm}" -f (Get-Date)
$Log = Join-Path $logDir "turnup_$stamp.log"
$results = New-Object System.Collections.ArrayList

function Say([string]$s, [string]$color = "Gray") { Write-Host $s -ForegroundColor $color; Add-Content $Log $s }
function Mark([string]$check, [string]$verdict, [string]$detail) {
  $c = switch ($verdict) { "PASS" { "Green" } "WARN" { "Yellow" } "FAIL" { "Red" } default { "Cyan" } }
  Say ("  [{0}] {1,-9} {2}" -f $verdict, $check, $detail) $c
  $prev = @($results | Where-Object Check -eq $check)       # a re-check (rtc set, ...) replaces its line
  foreach ($p in $prev) { $results.Remove($p) }
  [void]$results.Add([pscustomobject]@{ Check = $check; Result = $verdict; Detail = $detail })
}
function Head([string]$s) { Say ""; Say "== $s" "White" }
function Api([string]$path) { Invoke-RestMethod "$Bridge$path" -TimeoutSec 15 }
function Cmd([hashtable]$body) {
  $j = $body | ConvertTo-Json -Compress
  try { Invoke-RestMethod "$Bridge/api/command" -Method Post -Body $j -ContentType "application/json" -TimeoutSec 15 }
  catch {
    $msg = $_.ErrorDetails.Message
    if ($msg) { try { return ($msg | ConvertFrom-Json) } catch {} }
    [pscustomobject]@{ ok = $false; msg = $_.Exception.Message }
  }
}
function Console([string]$line) {
  Invoke-RestMethod "$Bridge/bridge/console" -Method Post -Body (@{ line = $line } | ConvertTo-Json -Compress) -ContentType "application/json" -TimeoutSec 15
}
function Status { Api "/api/status" }
function Keep { [void](Cmd @{ cmd = "extend" }) }     # CONFIG_AP times out after 10 min without a touch
function Ask([string]$q, [string]$choices, [string]$default) {
  while ($true) {
    $a = Read-Host "$q [$choices] (default $default)"
    if (-not $a) { $a = $default }
    $a = $a.Substring(0, 1).ToUpper()
    if ($choices.ToUpper().Contains($a)) { Add-Content $Log "  > $q : $a"; return $a }
  }
}
function UtcText([long]$t) { ([DateTimeOffset]::FromUnixTimeSeconds($t)).ToLocalTime().ToString("ddd HH:mm") }
function WaitState([string[]]$states, [int]$maxS) {
  $t0 = Get-Date
  while (((Get-Date) - $t0).TotalSeconds -lt $maxS) {
    try { $s = Status; if ($states -contains $s.state) { return $s } } catch {}
    Start-Sleep 1
  }
  $null
}

# wait for a move to end on `to` (step counter there, no steps outstanding); returns the
# lowest battery voltage seen meanwhile, and keeps CONFIG_AP alive
function WaitMove([double]$to, [int]$maxS) {
  $t0 = Get-Date; $low = 99.0; $n = 0
  while (((Get-Date) - $t0).TotalSeconds -lt $maxS) {
    Start-Sleep -Milliseconds 500
    $s = Status
    if ([double]$s.battery_v -lt $low) { $low = [double]$s.battery_v }
    if ((++$n % 60) -eq 0) { Keep }
    if ($s.target_minus_actual_usteps -eq 0 -and [math]::Abs([double]$s.pos_deg - $to) -lt 0.0005) { break }
  }
  $low
}

Say "=== site turn-up $(Get-Date -Format s) on $env:COMPUTERNAME ===" "White"

# ---- 1 board -------------------------------------------------------------------------
Head "1 board"
$st = $null
try { $st = Status } catch {}
if ($st) {
  Mark "bridge" "PASS" "already running at $Bridge"
} else {
  if (-not $Port) {
    $dev = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'CH340.*\((COM\d+)\)' } | Select-Object -First 1
    if (-not $dev) { Mark "usb" "FAIL" "no CH340 serial port: is the tracker plugged in and powered?"; exit 1 }
    $Port = [regex]::Match($dev.Name, 'COM\d+').Value
  }
  Mark "usb" "PASS" "tracker on $Port"
  $tee = Join-Path $logDir "bridge_$stamp.log"
  Start-Process python -ArgumentList "firmware\tools\usb_bridge.py", "--port", $Port, "--no-browser", "--tee", $tee `
    -WorkingDirectory $repo -WindowStyle Hidden
  for ($i = 0; $i -lt 20 -and -not $st; $i++) { Start-Sleep 1; try { $st = Status } catch {} }
  if (-not $st) { Mark "bridge" "FAIL" "the bridge did not answer (port busy? close Schedule Studio / other bridges)"; exit 1 }
  Mark "bridge" "PASS" "started, console tee $tee"
}
Say ("  state {0}, fault '{1}', uptime {2}s, heap {3}" -f $st.state, $st.fault_text, $st.uptime_s, $st.free_heap)
if ($st.night) { Say "  a night is in progress: this script will not interrupt it. Use the web UI (halt) first." "Yellow"; exit 1 }

# ---- 2 config ------------------------------------------------------------------------
Head "2 CONFIG_AP"
if ($st.state -ne "CONFIG_AP") {
  [void](Console "A")
  Start-Sleep 4
  $st = WaitState @("CONFIG_AP") 30
  if (-not $st) { Mark "config" "FAIL" "did not come up in CONFIG_AP"; exit 1 }
  Mark "config" "PASS" "restarted into CONFIG_AP (position re-seeded from the encoder)"
} else { Mark "config" "PASS" "already in CONFIG_AP" }

# ---- 3 arm ---------------------------------------------------------------------------
Head "3 arm / encoder"
$encOk = $st.encoder_magnet -eq "ok"
if ($encOk) { Mark "magnet" "PASS" ("ok (AGC {0}, magnitude {1})" -f $st.encoder_agc, $st.encoder_magnitude) }
else { Mark "magnet" "FAIL" "encoder magnet '$($st.encoder_magnet)': check the magnet and the sensor board" }
if ($st.encoder_map) { Mark "map" "PASS" "encoder map loaded" } else { Mark "map" "WARN" "no encoder map: readings are linear only" }
$off = [double]$st.encoder_deg
if ([math]::Abs($off) -le $HOME_TOL_DEG) {
  Mark "home" "PASS" ("arm at {0:N2} deg (home +/- {1})" -f $off, $HOME_TOL_DEG)
} else {
  Say ("  the arm reads {0:N2} deg, outside home +/- {1}. Transport knock, or someone moved it?" -f $off, $HOME_TOL_DEG) "Yellow"
  $a = if ($SkipMove) { "K" } else { Ask "Drive it home, or keep it where it is" "HK" "H" }
  if ($a -eq "H") {
    $r = Cmd @{ cmd = "home" }
    Say "  home: $($r.msg)"
    [void](WaitMove 0 900)                         # 180 deg home takes ~13 min
    Start-Sleep 2; $s = Status
    if ([math]::Abs([double]$s.encoder_deg) -le $HOME_TOL_DEG) { Mark "home" "PASS" ("driven home: encoder {0:N2} deg" -f $s.encoder_deg) }
    else { Mark "home" "WARN" ("driven home, encoder still {0:N2} deg: check the arm / gears" -f $s.encoder_deg) }
  } else { Mark "home" "WARN" ("left at {0:N2} deg: a scheduled night drives home first" -f $off) }
}

# ---- 4 fault -------------------------------------------------------------------------
Head "4 fault"
$st = Status
if ($st.fault_text -and $st.fault_text -ne "none") {
  Say "  fault: $($st.fault_text) (code $($st.fault_code))" "Yellow"
  $r = Cmd @{ cmd = "clear_fault" }
  if ($r.ok) { Mark "fault" "PASS" "'$($st.fault_text)' cleared" } else { Mark "fault" "FAIL" "clear refused: $($r.msg)" }
} else { Mark "fault" "PASS" "none" }

# ---- 5 driver ------------------------------------------------------------------------
Head "5 motor driver"
$d = $st.driver
if (-not $st.driver_uart) { Mark "driver" "FAIL" "TMC2209 not answering on UART (VM power? wiring?)" }
elseif ($d.ot -or $d.s2g -or $d.s2vs -or $d.open_load) {
  Mark "driver" "FAIL" ("flags ot={0} s2g={1} s2vs={2} open_load={3}" -f $d.ot, $d.s2g, $d.s2vs, $d.open_load)
} elseif ($d.otpw) { Mark "driver" "WARN" "over-temperature pre-warning" }
else { Mark "driver" "PASS" ("answering, {0} microsteps, no flags" -f $d.microsteps) }

# ---- 6 battery -----------------------------------------------------------------------
Head "6 battery (under load)"
$rest = [double]$st.battery_v
$min = $rest
if (-not $SkipMove -and $st.driver_uart) {
  Say "  moving 2 deg out and back to load the battery (keep clear of the arm)"
  foreach ($to in @(2, 0)) {
    $r = Cmd @{ cmd = "goto"; deg = $to }
    if (-not $r.ok) { Say "  goto $to : $($r.msg)" "Yellow"; continue }
    $v = WaitMove $to 120
    if ($v -lt $min) { $min = $v }
  }
  Keep
}
$detail = "{0:N2} V at rest, {1:N2} V under load (start needs {2}, tracking stops below {3})" -f $rest, $min, $BATT_START_V, $BATT_RUN_V
if ($min -lt $BATT_RUN_V) { Mark "battery" "FAIL" $detail }
elseif ($min -lt $BATT_START_V + 0.3) { Mark "battery" "WARN" $detail }
else { Mark "battery" "PASS" $detail }

# ---- 7 rtc ---------------------------------------------------------------------------
Head "7 RTC"
$st = Status
$pc = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
$dt = [long]$st.rtc_utc - $pc
$rtcDetail = "{0} local, {1:+0;-0} s vs this PC, {2} C" -f (UtcText $st.rtc_utc), $dt, $st.rtc_temp_c
if ($st.rtc_lost_power) {
  Mark "rtc" "FAIL" "oscillator stopped (coin cell?): time untrusted. $rtcDetail"
} elseif ([math]::Abs($dt) -gt $RTC_WARN_S) {
  Mark "rtc" "WARN" $rtcDetail
} else { Mark "rtc" "PASS" $rtcDetail }
if ($st.rtc_lost_power -or [math]::Abs($dt) -gt $RTC_WARN_S) {
  Say "  (the PC clock is only right if it synced recently; the GPS check below is the better reference)"
  if ((Ask "Set the RTC from this PC's clock" "YN" "N") -eq "Y") {
    $ms = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
    Start-Sleep -Milliseconds (1000 - ($ms % 1000))
    try {
      Invoke-RestMethod "$Bridge/api/time" -Method Post -Body (@{ utc = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() } | ConvertTo-Json -Compress) -ContentType "application/json" | Out-Null
      Mark "rtc" "PASS" "set from the PC clock"
    } catch { Mark "rtc" "FAIL" "set failed: $($_.Exception.Message)" }
  }
}

# ---- 8 gps ---------------------------------------------------------------------------
Head "8 GPS"
if ($SkipGps) { Mark "gps" "SKIP" "-SkipGps" }
else {
  [void](Console "G on")
  $t0 = Get-Date; $fix = $null; $lastShown = -1
  while (((Get-Date) - $t0).TotalSeconds -lt $GpsTimeoutS) {
    Start-Sleep 5; Keep
    $g = (Status).gps
    $el = [int]((Get-Date) - $t0).TotalSeconds
    if ($el - $lastShown -ge 15) { Say ("  {0,3}s  fix={1} sats={2} hdop={3}" -f $el, $g.fix, $g.sats, $g.hdop); $lastShown = $el }
    if ($g.fix -and $g.sats -ge 5) { $fix = $g; $fixS = $el; break }
  }
  if ($fix) {
    # the console's GPS line has its UTC (to the minute) next to the RTC
    Mark "gps" "PASS" ("fix in {0}s: {1} sats, HDOP {2}, {3:N5}, {4:N5}" -f $fixS, $fix.sats, $fix.hdop, $fix.lat, $fix.lon)
  } else {
    $g = (Status).gps
    Mark "gps" "FAIL" ("no fix in {0}s (sats {1}): open sky? antenna?" -f $GpsTimeoutS, $g.sats)
  }
  [void](Console "G off")
}

# ---- 9 camera ------------------------------------------------------------------------
Head "9 camera"
$cam = (Status).camera
if ($SkipCamera) { Mark "camera" "SKIP" "-SkipCamera" }
elseif ($cam.profile -eq "none") { Mark "camera" "FAIL" "no camera profile on the tracker" }
else {
  Say ("  profile {0}, BLE bonded {1}; discover: BLE wake, join its Wi-Fi, read it (up to 2 min)" -f $cam.profile, $cam.ble.bonded)
  if (-not $cam.ble.bonded) { Mark "ble" "WARN" "not bonded: the camera can't be woken from off (cam_pair from the web UI)" }
  $r = Cmd @{ cmd = "discover" }
  if (-not $r.ok) { Mark "camera" "FAIL" "discover refused: $($r.msg)" }
  else {
    $t0 = Get-Date
    do { Start-Sleep 3; $s = Status } while ($s.camera_discover -eq "running" -and ((Get-Date) - $t0).TotalSeconds -lt 180)
    $c = $s.camera
    $secs = [int]((Get-Date) - $t0).TotalSeconds
    if ($s.camera_discover -eq "ok") {
      $bits = @("answered in ${secs}s")
      if ($c.battery_pct -ne $null) { $bits += "battery $($c.battery_pct)%" }
      if ($c.sd_free_mb -ne $null) { $bits += "card {0:N1} GB free" -f ($c.sd_free_mb / 1024) }
      $bits += "BLE wakes ok/fail $($c.ble.ap_on_ok)/$($c.ble.ap_on_fail)"
      $v = "PASS"
      if ($c.battery_pct -ne $null -and $c.battery_pct -lt 30) { $v = "WARN" }
      if ($c.sd_free_mb -ne $null -and $c.sd_free_mb -lt 4096) { $v = "WARN" }
      Mark "camera" $v ($bits -join ", ")
    } else {
      Mark "camera" "FAIL" ("discover {0} after {1}s: {2} {3}" -f $s.camera_discover, $secs, $c.last_error, $c.ble.last_error)
    }
  }
  [void](WaitState @("CONFIG_AP") 10); Keep
}

# ---- 10 schedule ---------------------------------------------------------------------
Head "10 schedule"
try {
  $n = (Api "/api/schedule/nights?n=3").nights
  $first = $true
  foreach ($x in $n) {
    if ($x.skipped) { Say ("  {0}  skipped: {1}" -f $x.date, $x.skipped); continue }
    $line = "{0}  {1} -> {2}  ({3} h, {4}, preset '{5}', camera {6})" -f $x.date, (UtcText $x.start_utc), (UtcText $x.stop_utc), $x.hours, $x.rate, $x.preset, $x.camera_policy
    if ($first) { Mark "schedule" "PASS" "next: $line"; $first = $false } else { Say "             $line" }
  }
  if ($first) { Mark "schedule" "WARN" "no night in the next entries: nothing will run unattended" }
} catch { Mark "schedule" "WARN" "no valid schedule on the device" }

# ---- 11 reminders --------------------------------------------------------------------
Head "11 deployment"
$st = Status
if ($st.stay_awake) { Mark "awake" "WARN" "bench stay-awake is ON (press B to turn it off for a battery night)" }
else { Mark "awake" "PASS" "stay-awake off" }

# ---- summary -------------------------------------------------------------------------
Head "summary"
$results | Format-Table -AutoSize | Out-String -Width 200 | ForEach-Object { Say $_.TrimEnd() }
$fails = @($results | Where-Object Result -eq "FAIL").Count
$warns = @($results | Where-Object Result -eq "WARN").Count
Say ("{0} fail, {1} warn. Log: {2}" -f $fails, $warns, $Log) $(if ($fails) { "Red" } elseif ($warns) { "Yellow" } else { "Green" })

# ---- finish --------------------------------------------------------------------------
$f = switch ($Finish) { "Schedule" { "S" } "Test" { "T" } "Leave" { "L" } default { Ask "Next: [S]chedule (restart for tonight), [T]est track, [L]eave in CONFIG_AP" "STL" "S" } }
if ($f -eq "S") {
  [void](Console "Z")
  Say "  restarted: HOME, then LOCATE (GPS fix, saves the site, checks the RTC), then IDLE"
  Start-Sleep 5
  $t0 = Get-Date; $done = $false; $since = 0
  while (-not $done -and ((Get-Date) - $t0).TotalSeconds -lt 300) {
    Start-Sleep 3
    try {
      $lg = Api "/api/log?since=$since"
      $since = $lg.next
      foreach ($l in $lg.lines) {
        if ($l.msg -match 'LOCATE|IDLE|FAULT|sleep') { Say "  log: $($l.msg)" }
        if ($l.msg -match '\[IDLE\]|\[FAULT\]|WAIT_START|PREFLIGHT') { $done = $true }
      }
    } catch {}
  }
  $st = Status
  Say ("  state {0}; it now waits for the next night by itself" -f $st.state)
} elseif ($f -eq "T") {
  $m = Read-Host "Minutes (default $TestMinutes)"; if (-not $m) { $m = $TestMinutes }
  $useCam = -not $SkipCamera -and (Ask "With the camera on preset '$TestPreset'" "YN" "Y") -eq "Y"
  $body = @{ cmd = "test_track"; minutes = [int]$m; rate = "sidereal" }
  if ($useCam) { $body.camera = $true; $body.preset = $TestPreset }
  $r = Cmd $body
  Say "  test track: $($r.msg)"
} else {
  Say "  left in CONFIG_AP (it times out after 10 min without a touch)"
}
Say "=== done $(Get-Date -Format s) ===" "White"
