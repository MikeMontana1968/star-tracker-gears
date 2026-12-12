"""
Snap-in quick-release plate for the Sunpak Platinum Plus head, replacing the lost original.
The tracker's tripod base (1/4-20 nut glued in its floor) bolts onto it.

The head's receiver (measured 2026-12-06): a recess 35.7 wide x 34.8 long (lever wall to the
face of the ribbed downhill wall) x 8.7 deep. A spring-loaded lever at the uphill end swings a
cam with a 45 deg face over the plate's uphill edge; its top is flush with the rim and it
reaches into the recess. The plate's ends are one slope each, from the bottom edge to the top, at
the cam's angle (so it goes in either way round, like the original). The cam face measured ~64 deg
to its flat in a scan (2026-12-07), ~61 deg if the scan's height is scaled to the plate beside it;
60 is the user's estimate and what this uses.

  - plug 0.2 mm smaller than the recess all round, bottom on the recess floor
  - top 1.5 mm proud of the rim: the tracker base clears the lever by 1.5 mm
  - both ends a full-height END_ANGLE slope (60 deg: bottom 36.4 long, top 24.6, since
    2026-12-11 LEN_ADD; first print was 34.4 / 22.6): the cam bites on whichever is uphill
  - 1/4-20 hex-head bolt captive in a pocket on the underside, standing up through the
    middle into the tracker base's nut. A 1/2" bolt stands 6.8 mm proud of the top
    (through the base's 2.2 mm floor and ~4.6 mm into its 5.56 mm nut); 5/8" also fits.

Printed top face down (smooth bearing face; the pocket opens upward, no bridging).
Output: snap_plate.stl next to this script.
"""
import os
import numpy as np
import trimesh

REC_W, REC_L, REC_D = 35.7, 34.8, 8.7
CLR    = 0.2            # per side
PROUD  = 1.5            # top above the rim
END_ANGLE = 60.0       # deg, each end's slope from the bottom face
SIDE_C = 0.6            # small chamfer on the long top edges
HEX_AF = 11.11 + 0.35   # 1/4-20 hex head, 7/16" across flats, press/glue fit
HEX_D  = 4.3            # head 5/32" (~4.0) + 0.3
BOLT_D = 6.7            # 1/4" clearance
LEN_ADD = 2.0           # 2026-12-11: the user asked for the sloped ends 2 mm further apart
                        # (each 1 mm out, same angle): bottom 34.4 -> 36.4, top 22.6 -> 24.6

W = REC_W - 2 * CLR
L = REC_L - 2 * CLR + LEN_ADD
H = REC_D + PROUD

# side profile in (x along the length, z up), extruded across the width
from shapely.geometry import Polygon
RUN = H / np.tan(np.radians(END_ANGLE))
prof = Polygon([(0, 0), (L, 0), (L - RUN, H), (RUN, H)])  # ends: one slope each, edge to edge
body = trimesh.creation.extrude_polygon(prof, W)          # x: length, y: profile z, z: width
body.apply_transform(trimesh.transformations.rotation_matrix(np.pi / 2, [1, 0, 0]))  # profile z -> up
body.apply_translation(-body.bounds[0])                   # x 0..L, y 0..W, z 0..H

# long top edges: small chamfers (two rotated boxes)
for y in (0.0, W):
    cut = trimesh.creation.box([L + 2, SIDE_C * 2 ** 0.5, SIDE_C * 2 ** 0.5])
    cut.apply_transform(trimesh.transformations.rotation_matrix(np.pi / 4, [1, 0, 0]))
    cut.apply_translation([L / 2, y, H])
    body = body.difference(cut)

cx, cy = L / 2, W / 2
hexp = trimesh.creation.cylinder(radius=HEX_AF / 2 / np.cos(np.pi / 6), height=HEX_D * 2, sections=6)
hexp.apply_translation([cx, cy, 0])
hole = trimesh.creation.cylinder(radius=BOLT_D / 2, height=H * 3, sections=48)
hole.apply_translation([cx, cy, H / 2])
body = body.difference(hexp).difference(hole)

# print it top face down
body.apply_transform(trimesh.transformations.rotation_matrix(np.pi, [1, 0, 0]))
body.apply_translation(-body.bounds[0])
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "snap_plate.stl")
body.export(out)
print("snap plate (ends %.0f deg, top %.1f long): %.1f x %.1f x %.1f mm (%.1f mm proud of the rim), %.1f cm3, watertight %s -> %s"
      % (END_ANGLE, L - 2 * RUN, L, W, H, PROUD, body.volume / 1000, body.is_watertight, out))
