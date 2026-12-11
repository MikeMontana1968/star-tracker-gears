# Printing guide

What to print, in what order, and with what settings. Every file named here is
generated into `out/` by `.\build.ps1` — see [README.md](README.md) for the
design and [DESIGN_NOTES.md](DESIGN_NOTES.md) for why it is the way it is.

All-printed build, module-2 final stage. **2048:1**, `USTEPS_PER_REV = 13,107,200`
at 1/32 microstepping.

**Mechanical Rev C (2026-11-24): shafts 1-3 are 6 mm shoulder bolts and each gear
carries a 696ZZ.** See *Wheel bearings* below; it replaces the #12-screw build
(gears at `bore = 6.0`, 2026-10-23) and the nails before that. *Shafts* and
*Shaft spacers* are kept as the history.

## The gear train — 5 pieces from 4 files

| File | Qty | What |
|---|---|---|
| `pinion.stl` | 1 | 15T motor pinion, **D-shaft bore 5.45** for the NEMA17's 5.00 mm ground shaft |
| `stage.stl` | **2** | 120T + 15T compound, 8:1 — shafts 1 and 2 |
| `final_stage_gear.stl` | 1 | 120T module-1 wheel + **24T module-2** pinion, one piece — shaft 3 |
| `final_wheel_96T_m2_PRINTED.stl` | 1 | 96T module-2 output wheel, 196 mm OD, 4:1. **Ø22 bore, 6 bolts at r=18** — it locates on the hub register, not on its own bore |

Note `stage.stl` is **2**, not 3 — the third compound is `final_stage_gear.stl`,
which carries the coarse module-2 pinion.

## Baseplate — cut, not printed

121.5 x 174 mm, too big for either bed and wanting stiffness rather than
strength, so it is a cut part.

**6061 aluminium, 4.3 mm as ordered** (nearest stock to the 4.0 mm designed).
157 cm2, ~182 g.

The extra 0.3 mm changes nothing dimensional: **every gear height is referenced
from the plate's top face**, so thickness lives entirely below the datum. It
buys 24% more bending stiffness (t^3) for 13 g. Two fastener consequences:

- **Tower:** flange 4 + plate 4.3 = 8.3 mm of grip, then **M3x14** thread-forms
  5.7 mm into the lower tower half's clamp disc. No nuts.
- **Motor: countersink the four holes and use M3x8 flat head (ISO 10642).**
  The S1 120T wheel runs 2.0 mm above the plate and passes over the two motor
  screws on its side, 54 mm from S1, so a 3 mm socket-cap head hits it. A
  button head (1.65 mm) clears by 0.35 mm if you would rather not countersink.
  M3x10 is too long: 5.7 mm of thread past the plate bottoms out in the
  NEMA17's ~4.5 mm holes before it clamps. The rule is **thread = length -
  4.3, and it must be shorter than the motor's holes** -- gauge them with a
  drill bit.
- **Wedge:** the M5 hole nearest S1 is also under the S1 wheel. Nothing above
  the plate there may stand more than 1.5 mm proud: countersink it, or leave
  that bolt out.

**Watch for one thing on the DFM review:** the M3 holes are Ø3.4, which is
0.79 x material thickness. The usual laser rule is minimum hole diameter >= 1 x
thickness. This was already true at 4.0 mm (0.85x) and is slightly worse at
4.3. If the quote priced without comment it passed their check; if it comes
back flagged, this is why, and the fix is to open those four motor holes and
three flange holes to Ø4.5 and use washers. 3 mm works if the wedge
sits close to the output shaft; below 3 mm the bearing-tower flange will dimple
it.

**Send `out/docs/baseplate_cut.dxf`** — SendCutSend wants DXF. It carries the
outline as **4 ARC + 4 LINE** (the hull of circles decomposes exactly into arcs
joined by their common tangents) and every hole as a true **CIRCLE**: 16 of
them, 24 entities total.

Do **not** export DXF from OpenSCAD. Its writer emits the whole profile as
loose line segments — **708** of them for this part, with every hole a faceted
polygon and not one CIRCLE. Services reject or mis-cut that.

`baseplate_cut.svg` is the same geometry (17 closed contours) if a vendor
prefers SVG. R12 DXF has no reliable units record, so **state mm on upload**;
the file measures 121.50 x 174.00 mm, which is the giveaway if anything reads
it as inches.

**DFM note:** the tower flange bolt circle is Ø35, not Ø28. At Ø28 the web
between the plate's Ø22.4 spigot bore and each M3 was only **1.10 mm** — under
the min-feature rule for 4 mm aluminium. Ø35 gives 4.60 mm, and the tower
flange grew to Ø44 to suit, which still clears shaft 1's wheel by 2.5 mm.
`os_flange_bc` and `bp_tower_bc` must stay equal.

The outline is a hull of lobes at the five shaft centres, not a slab under the
whole gear footprint: **the wheels overhang the plate on purpose**, so the plate
only carries the shafts and the motor. That is what takes it from ~740 g to
170 g.

Holes, all in the SVG and on the 1:1 template:

| Where | What |
|---|---|
| S0 | dia 23 NEMA17 pilot boss + 4 x M3 on a 31 mm square |
| S1-S3 | dia 5.5 for #12 screws, nut under the plate (cut 4.9 for nails, drilled out by hand) |
| S4 | dia 22.4 tower clearance + 3 x M3 on dia 35 |
| S4 | **4 x M5 on dia 50 — the wedge/tripod interface** |

The wedge bolts are centred on the **output axis**, not the plate centroid. The
camera moment is reacted where it is generated, which is the shortest load path
and the reason the plate can be this thin.

`out/docs/baseplate_template.pdf` is the same thing at 1:1 on US Letter with
both scale bars — use it to check the SVG before ordering, or as a drilling
template on stock you cut yourself.

**One consequence:** shaft 0 has no usable spacer. Its hole is dia 23 for the
motor boss, so the 2 mm spacer would fall through. The motor pinion's height is
set by its grub screw on the NEMA17 shaft instead. Spacers 1-4 are unaffected.

## Output shaft and AS5600 encoder

The output is the one shaft that rotates: the encoder magnet has to sit on the
axis and turn with the wheel, and the camera load wants real bearings anyway.

| File | Qty | What |
|---|---|---|
| `output_tower_LOWER.stl` | 1 | clamp disc under the plate, spigot tube, lower 625ZZ pocket |
| `output_tower_UPPER.stl` | 1 | flange on the plate top, upper 625ZZ pocket |
| `output_tower_DOWELS.stl` | 1 | three Ø2.9 x 11.9 alignment dowels (they cross the plate) |
| `output_hub_lower.stl` | 1 | clamps the shaft, Ø21.5 register the wheel locates on (0.5 under the wheel's Ø22 bore, the post-under-hole rule; a Ø22 register printed 21.9 and would not go in) |
| `hub_washer.stl` | 1 | Ø7.2 x 1.0, sits on the upper bearing's inner race |
| `output_hub_upper.stl` | 1 | camera platform, 10 mm thick, pocket for a full 1/4"-20 nut |
| `gopro_base_adapter.stl` | 1 | 1.25" x 0.35" disc over the hub's 1/4"-20 bolt, under the GoPro base mount; Ø6.6 hole for the 0.24" bolt. 15-20 % infill, 3 walls |
| `magnet_cap.stl` | 1 | presses on the shaft end, 1.5 mm floor under the magnet |
| `as5600_bracket.stl` | 1 | slides up the tower spigot until it stops on the clamp disc. The breakout (23.5 square) glues into a 24.0 square recess in a square foot on the underside. Its top face bears on a 1.7 ledge only: the floor inside is open, so the chip, the 0603 parts and the header's solder stubs can't tilt it (a screwed-on board on a solid floor could). Sleeve Ø22.5 over the Ø22 spigot (`os_bkt_fit` 0.5; 0.3 was tight). Print foot down as exported; the ledge is a 1.7 overhang |

Also needed: a **5 mm ground shaft cut to 55 mm** (not a nail — this one runs
in bearings and carries the encoder), 2 x 625ZZ, a **diametrically** magnetised
6 x 2.5 magnet, a standard 1/4"-20 hex nut (7/16" AF x 7/32"), and an AS5600
breakout.

**The shaft is 55 mm, not the 65 you buy.** Its bottom end bottoms in the
magnet cap at z -33; its top end at z 22 is above the hub grub screw (z 17.5)
and below the camera nut (z 26.5). Rev A drew it to z 34, straight through
the nut.

**Verified geometry:** hubs Ø44, cap Ø9 x 9, bracket Ø30 x 29.2. Bearing
centres 30 mm apart. **Magnet face to sensor die = 2.0 mm**, inside the
AS5600's 0.5-3.0 mm window, and now set by the parts: the bracket stops on the
disc.

### The tower is two halves that clamp the plate

One piece will not print: bottom-up its first layer is a 166 mm2 ring under a
35 mm part, and top-down the flange becomes an 8 mm 90 degree ledge.

Rev A split it at z = 0 with a 45 degree cone under the flange. **That cone sat
inside the plate:** 32-44 mm across where it passed through a 22.4 mm hole, so
the flange could never seat, and a tower sitting high lifts the 96T wheel off
its pinion.

Rev B puts the plate between the halves:

- **Upper half**, z 0 to 14: Ø44 flange on the plate's top face, tube up to the
  upper bearing.
- **Lower half**, z -21 to -4.3: Ø41 x 6.5 clamp disc against the plate's
  underside, tube down to the lower bearing and the bracket spigot.
- **Nothing is inside the plate hole.** Three Ø3.2 sockets, 4 mm into each
  half, carry dowels that span both sockets and the plate (11.9 mm).
- **3 x M3x14 from the top:** clearance through the flange and plate, then
  thread-forming 5.7 mm into the disc. The plate is clamped, and it becomes
  part of the tower.

The disc is Ø41 rather than Ø44 for the wedge adapter: its M5s are at r 25 and
need adapter material between them and the disc. **The adapter needs a Ø42 x 7
relief** for the disc, and a through-hole of at least 32 mm for the bracket.

No glue: the halves never touch each other. Dry-fit the dowels, sandwich the
plate, screw down.

### Print orientation matters on four of these
- **Tower halves — the plate-facing face down**, both of them. Flange face for
  the upper half, disc top face for the lower. Each half then only gets
  narrower going up the print, so neither needs supports.
- **Magnet cap — magnet pocket down.** Small part: print three or four at once
  or the layers never cool.
- **Bracket — floor down.** Everything above it is open upward.
- **Hub washer** — batch it with the magnet caps for the same reason.

Both hubs print flat-face-down with no overhangs.

### Hub washer

The upper bearing's top face is flush with the tower top, and so was the lower
hub's underside, so the turning hub dragged on the fixed tower rim and the
bearing's outer race. The washer bears on the **inner race only**. Ø7.2 is
meant to stay inside the shield; hold it against a bearing and check that it
does before relying on it. Inner race, washer, hub and shaft all turn together, so a
printed washer never wears. The lower hub is 1 mm shorter to match, which keeps
the 96T wheel at z 21.5 inside its 24T pinion. A steel 5 x 7 x 1 shim works
too; a Ø10 washer does not, it rubs the shield.

### Stage gears have no grub-screw holes

Rev A cut a grub hole in `stage.stl` and `final_stage_gear.stl`. Those gears
turn on nails pressed into the plate, so a grub screw there locks the train.
Only the motor pinion and the lower hub take grub screws. If you printed Rev A
gears, leave the holes empty.

### Concentricity comes from the parts, not from you

The AS5600 needs the magnet centred over the die within ~0.25 mm. The bracket
therefore registers on the **same tower boss that holds the lower bearing**, so
concentricity is built in rather than dialled in. Do not substitute slotted
holes and eyeballing.

Firmware setup aid: read the AS5600's `AGC` and `MAGNITUDE` registers over I2C.
They tell you "too far / too close" as a number, so the air gap is measured
rather than guessed.

## Wheel bearings — mechanical Rev C (shafts 1-3)

Each compound gear turns on a **696ZZ (6 x 15 x 5, shielded)** in the underside
of its 120T wheel, on an **ISO 7379 shoulder bolt (6 mm shoulder, M5 thread)**.
The 15T pinions get no bearing: their root circle is 12.5 mm and the bearing is
15, so that end runs plain on the ground shoulder (`wb_plain` 6.5 nominal). Shaft 3's
24T module-2 pinion (root 43) takes a **second 696** in its top face.

**The bolt is not a clamp.** The shoulder's end bottoms on an M5 washer (DIN 125,
5.3 x 10 x 1) on the plate top; washer + M5 nylock underneath pull it down. The head
is then a fixed top stop. Inner races and spacers stack between washer and head and
stand still; the gear turns with the outer races. **The plate holes stay 5.5 — do
not ream them**, so each mesh can still be set with a paper strip before the nut
is tightened.

| Shaft | Gear z | 696 at z | Under the 696 (on the washer) | Shoulder | Above the gear |
|---|---|---|---|---|---|
| 1 | 2 - 14 | 1 (4 mm in, 1 mm proud) | nothing: it sits on the washer | **14 mm** | 0.7 mm of 6x10 shims -> 0.3 end play; head top 19.5, **output wheel at 21.5** |
| 2 | 8.5 - 20.5 | 7.5 (4 mm in, 1 mm proud) | printed spacer 6.5 | **20 mm** | 0.2 shim -> 0.3 end play |
| 3 | 15 - 27 | 15 (flush) **and 22** (in the pinion) | printed spacer 14.0 | **30 mm** | 2.0 inner-race spacer between the bearings, 3.8 printed collar + 0.2 shim under the head |

- **Why shafts 1-2 stand 1 mm proud:** a full-depth pocket would leave the wheel
  joined to its small pinion only through tooth stubs. `wb_floor` keeps a solid
  1 mm floor instead. Shaft 2's proud race clears shaft 1's wheel face by 0.5 mm.
- **Every pocket has a 0.3 mm relief (`wb_relief_d` 11) over its inner face**, so
  the gear bears on the outer race only and never rubs the stationary inner race.
- **Anything that touches an inner race is 8.5 OD or less** (`wb_isp_od`): spacer
  noses, the shaft-3 inner spacer and collar. It stays inside the shield.
- **Shaft 1's shoulder must be 14 mm.** A 16 puts the head against the output wheel.
- `SPACERS_shafts_1-3_696.stl`: shaft-2 spacer (6.5), shaft-3 spacer (14.0),
  shaft-3 inner spacer (2.0), shaft-3 collar (3.8). Shaft 1 needs none.
- **Print `_scratch/BEARINGGAUGE_696_pockets.stl` first** (15.0-15.7) and set
  `$WbFit` in `build.ps1` to (smallest pocket that seats with firm thumb pressure)
  minus 15.0, then rebuild `stage.stl` and `final_stage_gear.stl`. Set to 0.40 (snug in the 15.4 pocket, 2026-11-25).
- `wb_on = false` in the .scad brings back the old plain-bore gears.

**Assembly per shaft:** bolt down through the gear stack, washer on the plate,
nut + washer underneath finger-tight. Set the mesh with a paper strip, tighten,
then check the gear spins free with a hair of end play (add or remove shims under
the head). Shaft 3: no end play wanted; shim until it spins free without rocking.

## Shaft spacers

`SPACERS_shaft_0-4.stl` — five spacers, left to right = shafts 0,1,2,3,4:

| Shaft | Height | Sets |
|---|---|---|
| 0 | 2.0 mm | motor pinion off the plate |
| 1 | 2.0 mm | 120T wheel off the plate |
| 2 | 8.5 mm | one stage up |
| 3 | 15.0 mm | two stages up |
| 4 | 21.5 mm | output wheel |

Heights are computed as `sp_clr + (i-1) x (fw_wheel + z_gap)`, so if you switch
to the slim 3 mm-face stack they recompute to 2, 2, 6, 10, 14 automatically.

**The spacer OD is the tightest fit in the whole gearbox.** A spacer on shaft 2
shares a Z band with shaft 1's 120T wheel, 67.5 mm away with a 61 mm tip radius:

```
shaft only (r 2.5)   67.5 - 61 - 2.5 = 4.0 mm clear
10 mm spacer (r 5)   67.5 - 61 - 5.0 = 1.5 mm clear
13 mm spacer         67.5 - 61 - 6.5 = 0.0 mm  <-- hard wall
```

Same story for shaft 3 against shaft 2's wheel. Shafts 0, 1 and 4 are
unconstrained — their spacers never share a Z band with a neighbouring wheel.
**Never fit a stock 5 mm shaft collar (12-16 mm OD) at shafts 2 or 3.**

Printed on end so the end faces are first/last layers and come out flat; the
bore is chamfered both ends so first-layer squish cannot cock them over.

Note the 2 mm `sp_clr` under the lowest gear — earlier layouts had the shaft-1
wheel sitting at z = 0, i.e. rubbing on the baseplate.

## Shafts

Five shafts, 15–32 mm of working length each (see the spacer heights above,
plus the gear stack). They are FIXED — the gears turn on them.

**20d bright common nails, 0.192 in = 4.88 mm.** Closest standard nail to 5 mm,
and a better match to the as-printed 5.2 bore than true 5.00 mm stock would be.

Shafts 1-4 only. **Shaft 0 is the motor's own 5.00 mm ground shaft**, so
`pinion.stl` is cut differently from the rest:

| File | Bore | Flat |
|---|---|---|
| `pinion_bore5.30.stl` | 5.30 | 2.150 |
| **`pinion.stl`** | **5.45** | **2.225** |
| `pinion_bore5.60.stl` | 5.60 | 2.300 |

All three are `mount_type = "dshaft"` — the hole is a circle clipped by a flat,
matching the NEMA17 D-cut, so the pinion cannot slip however the grub screw
behaves. The flat tracks the bore at `2.0 + (bore - 5.0)/2`, because a printed
flat needs the same radial compensation the bore gets.

5.45 is the estimate from the 0.50 mm offset the fit gauge measured. Print all
three next to `stage.stl` — you need that gear anyway, and batching also fixes
the minimum-layer-time problem that makes a lone pinion droop. Try each on the
motor shaft and keep the tightest one that slides on without force.

| Nail | Diameter | Verdict |
|---|---|---|
| 16d common | 0.162 in / 4.11 mm | ~0.8 mm of slop — this is why the first test mount felt loose |
| **20d common** | **0.192 in / 4.88 mm** | **use this** |
| 30d common | 0.207 in / 5.26 mm | too fat for a 5.2 nominal bore that printed under |

Specify **common** and **bright**. Box nails and sinkers run a gauge thinner for
the same penny size; galvanised nails have a lumpy zinc coating and are useless
as a bearing surface.

- **Roll-test every nail** on glass or a saw table and keep the five straightest.
  A bent shaft is eccentricity, and on shaft 3 that is the dominant tracking
  error — see the error budget in [README.md](README.md).
- Cut the point off and square the end. A 20d is 4 in long; you need ~30 mm.
- Drive them **up from underneath** so the head (~8.9 mm, well under the 13 mm
  limit) seats against the underside of the baseplate. Positive location, and
  the head sits below everything so it fouls nothing.

**Upgrade path:** shaft 3 carries the final pinion and sets short-exposure
trailing. If measurement says it is the limit, replace that one with ground
stock — a 5 mm drill blank, or the shank of a cheap 5 mm HSS drill bit, both
ground to h8. That will need the bore opened, either by reaming or by
re-rendering `final_stage_gear.stl` at a larger `bore`.

## Calibration — print these FIRST

Three gauges, all in `out/_scratch/`, all sub-15-minute prints. Each exists
because a dimension on this printer cannot be predicted, only measured.

| File | Why |
|---|---|
| `BOREGAUGE_hole_diameters.stl` | Stepped holes 5.0–5.6. Push a real 5 mm shaft through (a 5 mm drill shank is a precise gauge pin); the smallest hole that turns freely is what `bore` should be. **Needed for the motor pinion** — a NEMA 17 shaft is ground 5.00 mm and will not enter a bore that printed at 4.9. Push the actual motor shaft through the gauge and re-render `pinion.stl` at that bore. The other four gears run on 4.88 mm nails and are fine as cut. |
| `FITGAUGE_post_diameters.stl` | Stepped posts. Already run → **4.70** on this printer. Re-run with `-D fg_d0=` if you change filament. |
| `TESTPLATE_15T_30T.stl` | Backlash jig, posts at 22.5 mm centres, cut for the measured 4.70. |
| `TEST_wheel_30T.stl` | The 30T mate for the test plate. Pairs with `pinion.stl`. |
| `BEARINGGAUGE_pockets.stl` | **Print before the bearing tower.** Eight stepped pockets, 16.0 to 16.7. Printed holes come out undersize, so a nominal 16.0 pocket will not take a 16.0 bearing. Push a real 625ZZ into each; use the smallest that seats with firm thumb pressure — not one you have to hammer, and not one it drops into. Then set `os_brg_fit` (or `$BrgFit` in `build.ps1`) to that value minus 16.0. |

## Laser option

`final_wheel_96T_m2_laser.svg` — the same 96T wheel as a flat profile for
SendCutSend, cut at `backlash = 0.35`, 60 points per flank. Only needed if you
decide to have the final wheel cut from .063″ aluminium instead of printing it.
Ignore it otherwise.

## Bench stand

| File | Qty | What |
|---|---|---|
| `stand_motor_tube.stl` | 1 | square tube, 42.8 inside (slides over the 42.3 motor), 3.2 walls, 76.2 (3") long. Its top rim carries the plate; the motor only locates it. 16.5 wide x 32 deep notch at the top of the -X face (away from the gears) for the motor's connector tab. Print on its end as exported |
| `stand_base.stl` | 1 | Ø170 x 5 disc with a 10 mm socket the tube drops into (0.25 a side). Glue it, or 4 x M3x12 cap screws up from underneath into the tube's corner bosses (counterbored, thread-forming into Ø2.7) |
| `stand_base_tripod.stl` | 1 | Alternative to `stand_base`: Ø79.8 x 8 disc (1/4" past the tube's corners) for a tripod. The same 4 x M3x12 up from underneath into the tube's corner bosses (counterbored, 2 mm grip); a 0.4 mm outline marks where the tube sits. Glue a 1/4"-20 hex nut (7/16" AF) into the pocket in the top face. The tripod screw comes up through the 2.2 mm floor, so tightening pulls the nut onto the floor, not out of the glue. Print top up, no support |
| `stand_tripod_cap.stl` | 1 | Alternative to both bases, for the Sunpak head's snap plate (`cad/tripod_wedge/snap_plate.stl`): just a bottom for the tube, 49.2 square (its own footprint) x 9.3. The same 4 x M3x12 up from underneath into the foot bosses (counterbored, 2 mm grip); glue a 1/4"-20 hex nut into the pocket in the top face and the plate's captive bolt comes up through the 2.2 floor (~4.6 mm into the nut). A 1.2 mm cross-shaped recess in the underside takes the plate's top either way round, 90° apart (60° walls, 0.25 play), so the tracker can't twist on the one bolt. Print **top face down** (as exported), no support; 5 walls, 40% gyroid |

Square rather than round: a round tube clearing the motor's corners would be
~66 across and hit the output tower's Ø41 disc at shaft 4, 52.5 mm away. The
square one clears it by 7.6 and the AS5600 bracket by 13.

## Controller box

| File | Qty | What |
|---|---|---|
| `pcb_box.stl` | 1 | 165 x 110 x 37.6 box for the 150 x 100 board (28 above the board: tallest part measured 25.4). Small end against the motor tube's -X face. Its two full-height ears hug the tube's sides, gusseted to the end wall at the foot and mid-height. Glue, and/or an M3x8 through each ear into the tube wall (drill the tube 2.5). The end wall's opening lines up with the tube's tab notch. Board drops onto four pinned standoffs and four snap hooks catch it. Print open side up |
| `pcb_lid.stl` | 1 | **Clear-top lid frame, panel held from underneath (2026-11-28).** 1.6 top flange with a 1/2" footing round the opening; the panel bears up against its underside and overlaps it by 7.7 mm. The outer 4.5 mm runs down to the rim and retains the panel's edges. The far end is wider to clear the lid-screw bosses, and the tube end (under the plate) wider again, clear of the lid leaves. Top is flush with the old lid top, which sits flush with the plate's underside. Contact label recessed in the top bands. Exported top-down, **no support needed** |
| clear panel | 1 | **OPTIX 0.118" (1/8", 3.0 mm) clear acrylic** (Home Depot, e.g. 24 x 48 sheet). Cut a plain **139 x 100** rectangle (no mitred corners: the far-end footing is wider, past the lid-screw bosses). `out/docs/pcb_lid_panel_template.svg` is a 1:1 template. Score and snap. Run a bead of clear silicone round the footing's underside and press the panel up into the frame: that holds it and seals the top. It hangs 1.2 below the rim, 1.4 clear of the tallest part on the board |
| `pcb_lid_gps_carriers.stl` | 1 | GPS antenna cup + module cradle, each with a 1 mm top plate. Glue (clear epoxy or VHB) to the panel's underside, in the positions shown by `part="pcbview"` |

- **Lid screws:** 2 x M3x12 socket caps at the far end, down into the corner posts.
  The tube-end corners are under the plate, so there the lid has two leaves
  hanging into the box, and 2 x M3x8 socket caps go in sideways through the walls.
  All four sit in 3.2-deep counterbores, 0.2 below flush. The holes are modelled,
  so there is nothing to drill.
- **Openings:** -Y wall, J1 12 V wires and the J2 camera USB-A (sized for the
  plug's moulding). +Y wall, J3 camera 5 V wires, plus notches at the rim for the
  J7 encoder and J8 home cables. Lid: the whole top is the clear panel, so the
  OLED (and everything else) shows through.
- **GPS:** inside, on the panel's underside (the glued-on carriers), past the plate's edge. The aluminium
  plate would block it anywhere under the plate. It is NOT over the power section
  (parts up to 25.4). The patch antenna snaps face-up into a pocket over the
  ESP32's WROOM half (~13 tall). The GY-NEO6MV2 board slides into rails over the
  empty strip between the ESP32 and the bottom headers, parts toward the lid,
  with J9 right below it.
- **SW1 CONFIG and the ESP32's micro-USB:** reach them with the lid off. There
  is no button hole in the top (sealed lid), and the USB port is 43 mm inside the
  board edge, behind the regulator. Program over Wi-Fi.
- **Edges:** 1/8" round-over outside. The bed-side edges (box bottom, lid top)
  have a 45-degree foot so the first layers don't droop.
- **Clearance:** the box bottom is 41.2 below the plate's underside. The stand's
  socket collar is 66.2 below it.
- **Still to confirm:** the DS3231 module was not in J6 when measured. A ZS-042
  standing upright in it is ~46 tall and will NOT fit under the 28 mm
  (`pb_tall`). The GY-NEO6MV2 sizes (`pb_ant`, `pb_gps`) are typical values;
  measure yours.

## `out/docs/`

| File | What |
|---|---|
| `assembly.png` | Assembled 3/4 view — the whole gearbox on its baseplate |
| `assembly_exploded.png` | Same, every gear lifted 45 mm so the spacers and shafts are visible |
| `assembly_top.png` | Plan view, matches the baseplate template |
| `baseplate_template.pdf` | **1:1 drilling template**, US Letter portrait |
| `baseplate_assembly_guide.pdf` | bench reference: what sits on each shaft, spacer heights, fasteners. **Not to scale** |

The PDF must be printed at **100% / Actual size** — no page scaling, no
fit-to-page. It carries a 100 mm scale bar on each axis; measure both with a
rule before you drill. Regenerate it with `.\build.ps1 -Only baseplate_template.pdf`.

Render the assembly views with `.\build.ps1 -Group docs`.

## `out/_scratch/`

Calibration gauges, the backlash test jig, and superseded exports. Nothing in
there is part of the final build, and it is gitignored — but the gauges and the
test plate are re-runnable tools, not rubbish. Rebuild them with
`.\build.ps1 -Group calibration`.

## `out/gcode/`

One `.gcode` per printed STL, sliced by `cura_slice.py` through CuraEngine with
whatever printer, quality, material and nozzle the **Cura GUI has active**
(today: Ender-3 V3 SE, Dynamic Quality, generic PLA, 0.4). Change a setting in
Cura and the next slice picks it up. `.\build.ps1` slices everything; `-Only
<part>` re-slices just that part; `.\build.ps1 -Group gcode` slices without
rebuilding. One-off overrides: `python cura_slice.py --set infill_sparse_density=15 gopro`.
The lower tower half is flipped plate-face-down automatically (`FLIP` in the
script). Gitignored like the STLs. The baseplate is skipped (it is cut, not printed).

## Print notes

Accuracy problem, not a strength problem — see the settings table in
[README.md](README.md). The three that matter most:

- **Walls = 4.** At module 1 a tooth is ~1.57 mm thick, so 4 walls makes it
  100 % perimeter. This decides your flank quality.
- **Z Seam = Random**, at least for pinions. A stacked seam puts a ridge on one
  tooth, which is the once-per-revolution drag spot found on the first test pair.
- **Don't print a pinion alone** — 17 mm layers give no cooling time. Batch them.

For the 196 mm final wheel: brim it, and consider `-D lighten=false`. Flatness
matters more than weight on that part, and the default lightening leaves ~4 mm
webs at this diameter.
