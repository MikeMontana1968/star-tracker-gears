#requires -Version 5.1
<#
.SYNOPSIS
    Regenerate every build artifact for the sidereal drive gearbox.

.DESCRIPTION
    One source of truth: star_tracker_gears.scad. Everything under out/ is
    generated from it. This script carries the exact -D flags for each part,
    including the printer calibration constants measured on this machine.

.EXAMPLE
    .\build.ps1                     # everything
    .\build.ps1 -Group gears        # just the parts you print
    .\build.ps1 -Only pinion.stl    # one target
    .\build.ps1 -List               # show targets without building
#>
[CmdletBinding()]
param(
    [ValidateSet('all', 'gears', 'encoder', 'calibration', 'docs', 'gcode')]
    [string] $Group = 'all',
    [string] $Only,
    [switch] $List,
    [string] $OpenScad = 'C:\Program Files\OpenSCAD\openscad.exe'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
$scad = Join-Path $root 'star_tracker_gears.scad'
$out  = Join-Path $root 'out'

# ---------------------------------------------------------------------------
#  PRINTER CALIBRATION — measured, not guessed. See PRINTING.md.
# ---------------------------------------------------------------------------
# A printed post must run ~0.50 mm under a printed hole's nominal diameter for
# a snug rotating fit on this machine (hole shrink + post growth combined).
$Bore      = 6.00   # gears 1-4, running on #12 screws (5.49 mm major dia) + the 0.50 rule.
                    # Was 5.20 for 4.88 mm 20d nails; the nails did not work out.
$MotorBore = 5.45   # motor pinion, on the NEMA17's 5.00 mm ground shaft
$MotorFlat = 2.225  # D-cut flat: 2.0 + (MotorBore - 5.0) / 2
$PostD     = 4.70   # test-plate posts, from FITGAUGE
$BrgFit    = 0.50   # 625ZZ pocket allowance -- SET FROM THE BEARING GAUGE
$WbFit     = 0.40   # 696ZZ wheel-bearing pockets (shafts 1-3, mech Rev C) --
                    # from BEARINGGAUGE_696 (2026-11-25): snug in the 15.4 pocket
$OutBolts  = 6      # output wheel clamp bolts
$OutBoltR  = 18     # ...on this radius, clear of the 22 mm register
$OutBore   = 22     # output wheel centre bore = os_reg_d, the register it sits on
$RegFit    = 0.50   # register post under the wheel bore (post-under-hole rule above). At 0 the
                    # printed register and bore both came out 21.9 and would not go together.
$PlateT    = 4.3    # baseplate thickness, mm (as ordered)

# ---------------------------------------------------------------------------
#  TARGETS
# ---------------------------------------------------------------------------
$targets = @(
  # --- the five pieces you actually print -------------------------------
  @{ g='gears'; f='pinion.stl';                     p='pinion';
     d=@("mount_type=\`"dshaft\`"", "bore=$MotorBore", "d_flat=$MotorFlat") }
  @{ g='gears'; f='pinion_bore5.30.stl';            p='pinion';
     d=@("mount_type=\`"dshaft\`"", 'bore=5.30', 'd_flat=2.15') }
  @{ g='gears'; f='pinion_bore5.60.stl';            p='pinion';
     d=@("mount_type=\`"dshaft\`"", 'bore=5.60', 'd_flat=2.30') }
  # mech Rev C: 696ZZ in the wheel underside, pinion plain on a 6 mm shoulder
  # bolt; shaft 3 also has a 696 in its pinion top (see PRINTING.md)
  @{ g='gears'; f='stage.stl';                      p='stage';      d=@("wb_fit=$WbFit") }
  @{ g='gears'; f='final_stage_gear.stl';           p='finalstage'; d=@("wb_fit=$WbFit") }
  @{ g='gears'; f='SPACERS_shafts_1-3_696.stl';     p='wbspacers';  d=@() }
  @{ g='gears'; f='SPACER_KIT_6mm_shoulder.stl';    p='wbkit';      d=@() }
  @{ g='gears'; f='final_wheel_96T_m2_PRINTED.stl'; p='finalwheel';
     d=@("bore=$OutBore", "bc_holes=$OutBolts", "bc_r=$OutBoltR") }
  # Rev D: fixed index for the wheel's 24 h dial, a cap over shaft 3's
  # shoulder-bolt head. Exported roof-down, as it prints.
  @{ g='gears'; f='dial_pointer.stl';               p='dialpointer'; d=@() }

  # --- output shaft + AS5600 encoder ------------------------------------
  # The tower is two halves that clamp the baseplate between them -- see
  # PRINTING.md. There is no one-piece tower any more.
  @{ g='encoder'; f='output_tower_LOWER.stl';  p='towerlower';
     d=@("os_brg_fit=$BrgFit") }
  @{ g='encoder'; f='output_tower_UPPER.stl';  p='towerupper';
     d=@("os_brg_fit=$BrgFit") }
  @{ g='encoder'; f='output_tower_DOWELS.stl'; p='towerdowels'; d=@() }
  @{ g='encoder'; f='output_hub_lower.stl'; p='hublower';
     d=@("bc_holes=$OutBolts", "bc_r=$OutBoltR", "os_reg_d=$($OutBore - $RegFit)") }
  @{ g='encoder'; f='output_hub_upper.stl'; p='hubupper';
     d=@("bc_holes=$OutBolts", "bc_r=$OutBoltR") }
  @{ g='encoder'; f='magnet_cap.stl';     p='magnetcap';     d=@() }
  @{ g='encoder'; f='hub_washer.stl';     p='hubwasher';     d=@() }
  @{ g='gears';   f='baseplate_4mm.stl';  p='baseplate';     d=@("bp_t=$PlateT") }
  @{ g='docs';    f='docs/baseplate_cut.svg'; p='baseplatecut'; d=@() }
  @{ g='encoder'; f='as5600_bracket.stl'; p='as5600bracket'; d=@() }
  # optional washers for the bracket's pocket, under the magnet (plastic does
  # not affect the field): a 2 mm ring round the magnet cap, or a thin solid disc
  @{ g='encoder'; f='as5600_washer_1.5mm_disc.stl'; p='bracketwasher'; d=@('bkt_washer_t=1.5', 'bkt_washer_id=0', 'bkt_washer_od=21.5') }
  # holds the female Dupont housings on the AS5600's two rows together; glue them in
  @{ g='encoder'; f='as5600_dupont_holder.stl'; p='dupontholder'; d=@() }
  # camera end: 1.25" x 0.35" disc over the upper hub's 1/4"-20 bolt
  @{ g='encoder'; f='gopro_base_adapter.stl'; p='goproadapter'; d=@() }
  # bench stand: tube over the motor, plugs into the base (glue or 4 x M3x12 from below)
  @{ g='gears'; f='stand_motor_tube.stl'; p='standtube'; d=@() }
  @{ g='gears'; f='stand_base.stl';       p='standbase'; d=@() }
  # tripod alternative: disc 1/4" past the tube corners, 1/4"-20 nut glued into its top
  @{ g='gears'; f='stand_base_tripod.stl'; p='tripodbase'; d=@() }
  @{ g='gears'; f='stand_tripod_cap.stl'; p='tripodcap'; d=@() }
  # controller box on the motor tube: box, lid (printed top-down)
  @{ g='gears'; f='pcb_box.stl';     p='pcbbox';     d=@() }
  @{ g='gears'; f='pcb_lid.stl';     p='pcblid';     d=@() }
  @{ g='gears'; f='pcb_lid_gps_carriers.stl'; p='pcblidgps'; d=@() }
  @{ g='docs';  f='docs/pcb_lid_panel_template.svg'; p='pcblidpanel'; d=@() }
  # short fit-test of the tube (same section, notch and bosses), to try on the motor first
  @{ g='calibration'; f='TEST_stand_motor_tube_45mm.stl'; p='standtube'; d=@('ms_h=45') }
  @{ g='gears'; f='SPACERS_shaft_0-4.stl';          p='spacers';    d=@("bore=$Bore") }

  # --- calibration and test rig, into _scratch --------------------------
  @{ g='calibration'; f='_scratch/BOREGAUGE_hole_diameters.stl'; p='boregauge'; d=@() }
  @{ g='calibration'; f='_scratch/FITGAUGE_post_diameters.stl';  p='fitgauge';  d=@() }
  @{ g='calibration'; f='_scratch/TESTPLATE_15T_30T.stl';        p='testplate';
     d=@("tp_post_d=$PostD") }
  @{ g='calibration'; f='_scratch/TEST_wheel_30T.stl';           p='testwheel';
     d=@('zw=30', "bore=$Bore") }
  @{ g='calibration'; f='_scratch/BEARINGGAUGE_pockets.stl';     p='bearinggauge'; d=@() }
  @{ g='calibration'; f='_scratch/BEARINGGAUGE_696_pockets.stl'; p='bearinggauge'; d=@('bpg_d0=15.0') }

  # --- documentation ----------------------------------------------------
  # Laser profile: high flank resolution and a looser backlash, because a
  # cutting service gives you no second try.
  @{ g='docs'; f='docs/final_wheel_96T_m2_laser.svg'; p='lasercut';
     d=@('flank_pts=60', 'backlash=0.35') }
  @{ g='docs'; f='docs/assembly.png';          p='assembly'; d=@()
     img='1800,1350'; cam='0,0,0,58,0,22,0' }
  @{ g='docs'; f='docs/assembly_exploded.png'; p='assembly'; d=@('explode=45')
     img='1800,1350'; cam='0,0,0,68,0,22,0' }
  @{ g='docs'; f='docs/assembly_top.png';      p='assembly'; d=@()
     img='1500,1500'; cam='0,0,0,0,0,0,0' })

if ($List) {
    $targets | ForEach-Object { "{0,-12} {1}" -f $_.g, $_.f }
    "{0,-12} {1}" -f 'docs', 'docs/baseplate_template.pdf  (make_baseplate_pdf.py)'
    "{0,-12} {1}" -f 'docs', 'docs/baseplate_cut.dxf       (make_baseplate_dxf.py)'
    "{0,-12} {1}" -f 'docs', 'docs/baseplate_assembly_guide.pdf (make_baseplate_guide.py)'
    "{0,-12} {1}" -f 'docs', 'docs/final_wheel_24h_dial.pdf (make_dial_pdf.py)'
    return
}

if (-not (Test-Path $OpenScad)) {
    throw "OpenSCAD not found at '$OpenScad'. Pass -OpenScad <path>."
}

$selected = $targets | Where-Object {
    ($Group -eq 'all' -or $_.g -eq $Group) -and
    (-not $Only -or $_.f -like "*$Only*")
}

# The PDF/DXF docs are built by python further down, not by OpenSCAD, so they
# are not in $targets. Count them here or -Only on one of them throws.
$pyDocs = @('baseplate_template.pdf', 'baseplate_cut.dxf',
            'baseplate_assembly_guide.pdf', 'final_wheel_24h_dial.pdf', 'dial_arcs')
$pyMatched = ($Group -eq 'all' -or $Group -eq 'docs') -and
             ((-not $Only) -or @($pyDocs | Where-Object { $_ -like "*$Only*" }).Count -gt 0)

$sliceAll = $Group -eq 'gcode' -or ($Group -eq 'all' -and -not $Only)
if (-not $selected -and -not $pyMatched -and -not $sliceAll) {
    throw "No targets matched Group='$Group' Only='$Only'."
}

$fail = 0
foreach ($t in $selected) {
    $dst = Join-Path $out $t.f
    $dir = Split-Path -Parent $dst
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }

    $args = @('-o', $dst, '-D', "part=\`"$($t.p)\`"")
    foreach ($d in $t.d) { $args += @('-D', $d) }
    if ($t.img) {
        $args += @("--imgsize=$($t.img)", "--camera=$($t.cam)",
                   '--autocenter', '--viewall', '--colorscheme=Tomorrow')
    }
    $args += $scad

    Write-Host ("-> {0}" -f $t.f) -ForegroundColor Cyan
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $log = (& $OpenScad @args 2>&1 | Out-String)
    $ErrorActionPreference = $prev
    if ($LASTEXITCODE -ne 0) {
        Write-Host "   FAILED (exit $LASTEXITCODE)" -ForegroundColor Red
        Write-Host $log
        $fail++
        continue
    }
    # A watertight solid reports "Simple: yes". Meshes only.
    if ($dst -like '*.stl') {
        if ($log -match 'Simple:\s+yes') {
            $v = if ($log -match 'Volumes:\s+(\d+)') { $Matches[1] } else { '?' }
            Write-Host "   ok  manifold, $v volumes" -ForegroundColor Green
        } else {
            Write-Host "   WARNING: not reported manifold" -ForegroundColor Yellow
            $fail++
        }
    } else {
        Write-Host "   ok" -ForegroundColor Green
    }
}

# ---- the 1:1 drilling template ---------------------------------------------
if ($Group -eq 'all' -or $Group -eq 'docs') {
    if (-not $Only -or 'baseplate_template.pdf' -like "*$Only*") {
        Write-Host '-> baseplate template + cut DXF + assembly guide' -ForegroundColor Cyan
        Push-Location $root
        try {
            python (Join-Path $root 'make_baseplate_pdf.py') | Out-Null
            python (Join-Path $root 'make_baseplate_dxf.py') | Out-Null
            python (Join-Path $root 'make_baseplate_guide.py') | Out-Null
            if ($LASTEXITCODE -eq 0) {
                Write-Host '   ok' -ForegroundColor Green
            } else {
                Write-Host '   FAILED' -ForegroundColor Red; $fail++
            }
        } finally { Pop-Location }
    }
}

# ---- 24 h sidereal dial for the final gear ---------------------------------
# One output revolution = one sidereal day, so the face is graduated in
# sidereal hours, not civil ones. The bore and bolt circle are passed in
# rather than duplicated in the script: the dial has to match the wheel this
# build actually cuts, and the lightening holes are derived from them.
if ($Group -eq 'all' -or $Group -eq 'docs') {
    if (-not $Only -or 'final_wheel_24h_dial.pdf' -like "*$Only*") {
        Write-Host '-> 24 h sidereal dial (final gear)' -ForegroundColor Cyan
        Push-Location $root
        try {
            $dialArgs = @('--bore', $OutBore, '--bolts', $OutBolts, '--bolt-r', $OutBoltR)
            python (Join-Path $root 'make_dial_pdf.py') @dialArgs | Out-Null
            if ($LASTEXITCODE -eq 0) {
                Write-Host '   ok' -ForegroundColor Green
            } else {
                Write-Host '   FAILED' -ForegroundColor Red; $fail++
            }
        } finally { Pop-Location }
    }
}

# ---- G-code: every printed STL through CuraEngine, out/gcode/ ---------------
# cura_slice.py takes printer, quality, material and nozzle from whatever the
# Cura GUI has active. Runs for -Group all / gcode, and after -Only <stl> so a
# rebuilt part never sits next to stale G-code.
$builtStl = @($selected | Where-Object { $_.f -like '*.stl' -and $_.f -notlike '_scratch/*' })
if ($sliceAll -or ($Only -and $builtStl.Count -gt 0)) {
    Write-Host '-> G-code (CuraEngine, active Cura profile)' -ForegroundColor Cyan
    Push-Location $root
    try {
        # @() outside the if: a one-element result would otherwise unroll to a bare
        # string, and splatting that passes nothing -- so every STL got re-sliced
        $names = @()
        if (-not $sliceAll) { $names = @($builtStl | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_.f) }) }
        $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        python (Join-Path $root 'cura_slice.py') @names 2>&1 | ForEach-Object { "   $_" }
        $code = $LASTEXITCODE
        $ErrorActionPreference = $prev
        if ($code -eq 0) {
            Write-Host '   ok' -ForegroundColor Green
        } else {
            Write-Host '   FAILED' -ForegroundColor Red; $fail++
        }
    } finally { Pop-Location }
}

# ---- the same dial as laser-etch aluminium arcs (quarters and sixths) -------
if ($Group -eq 'all' -or $Group -eq 'docs') {
    if (-not $Only -or 'dial_arcs' -like "*$Only*") {
        Write-Host '-> sidereal dial arcs (laser etch)' -ForegroundColor Cyan
        Push-Location $root
        try {
            python (Join-Path $root 'make_dial_arcs.py') | Out-Null
            if ($LASTEXITCODE -eq 0) {
                Write-Host '   ok' -ForegroundColor Green
            } else {
                Write-Host '   FAILED' -ForegroundColor Red; $fail++
            }
        } finally { Pop-Location }
    }
}

if ($fail -gt 0) {
    Write-Host "`n$fail target(s) failed." -ForegroundColor Red
    exit 1
}
Write-Host "`nAll targets built." -ForegroundColor Green
