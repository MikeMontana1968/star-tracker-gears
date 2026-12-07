"""
Support wedge for the Sunpak Platinum Plus pan/tilt head, for the platform tilted to
56 deg (polar axis at ~34 deg: the tracker's output axis is square to its base).

The wedge sits on the flat top of the head's body, under the tilted platform, and carries
the tracker's weight so the tilt lock isn't holding it by friction alone. A lip hooks down
over the body's outer end: the platform pushes the wedge outward (its underside is at 56 deg,
so the push is mostly sideways) and friction alone would not hold it.

Geometry is from the Scaniverse scan of 2026-12-06 20:34 (the head locked at the observing
tilt), in a frame where U is horizontal, across the tilt axis, positive towards the hinge,
Y is up along the centre column, and W runs along the tilt axis. Measured from the scan:
  platform face            56.3 deg from horizontal (centre column plumb within 1 deg)
  platform underside       plane  Y = 72.8 - 1.669 (U + 0.5)        (59 deg, rms 0.6 mm)
  body top                 Y 27-29.5 (highest at a raised patch), U -50 .. +13
  body outer end           U = -50; hinge-block wall U ~ +13
Scan accuracy is ~1 mm, so the wedge rests on the high points; set the tilt with the
wedge in place and lock it with the platform resting on the wedge.

Prints on its side (the profile flat on the bed): no supports, layer lines run along
the load. Output: support_wedge.stl next to this script.
"""
import math, os
import numpy as np
import trimesh
from shapely.geometry import Polygon

TOP    = 29.7           # crest of the body's cylinder (the cradle is cut from here down)
SIDE   = 21.8           # the wedge's lowest face: the cradle's sides come down to here
UR     = 11.0           # hinge-side face (the hinge-block wall is at ~+13)
UL     = -14.0          # where the slanted face stops (the platform ends at ~-17)
END_U  = -50.8          # lip inner face: body end at -50, 0.8 mm play
LIP_T  = 4.0            # lip thickness
LIP_D  = 8.0            # how far the lip hangs down the body's end
LIP_H  = 6.0            # lip top above the bottom face
WIDTH  = 32.0           # along the tilt axis, centred on the body's cylinder

def under(u):           # the platform's underside, from the scan
    return 72.8 - 1.669 * (u + 0.5)

prof = [(UR, SIDE), (UR, under(UR)), (UL, under(UL)),
        (END_U, TOP + LIP_H), (END_U - LIP_T, TOP + LIP_H), (END_U - LIP_T, TOP - LIP_D),
        (END_U, TOP - LIP_D), (END_U, SIDE)]
poly = Polygon(prof)
# relief channel: the underside has a ridge (rib or screw boss), ~1.5 mm proud, at U -3 .. +1
# (Y ~69-75) across the wedge's width. A 3 mm deep channel, 9 mm along the slope, clears it.
RELIEF_U, RELIEF_LEN, RELIEF_DEP = -1.2, 9.0, 3.0
nrm = np.array([0.858, 0.514]); nrm /= np.linalg.norm(nrm)     # underside normal, into the wedge is -nrm
along = np.array([-nrm[1], nrm[0]])                             # up the slope
c = np.array([RELIEF_U, under(RELIEF_U)])
box = [c + along * a + (-nrm) * d for a, d in
       [(-RELIEF_LEN / 2, -2), (RELIEF_LEN / 2, -2), (RELIEF_LEN / 2, RELIEF_DEP), (-RELIEF_LEN / 2, RELIEF_DEP)]]
poly = poly.difference(Polygon(box))
m = trimesh.creation.extrude_polygon(poly, WIDTH)          # W = 0 .. WIDTH, cradle centred
m.apply_translation([0, 0, -WIDTH / 2])                     # W = 0 on the body's axis

# cradle: the body's top is a cylinder, D 40.6 (the calipers' reading; the scan agrees),
# axis along U, crest at TOP. Cut it out of the underside for U inside the body's length,
# so the wedge sits astride the cylinder and can't slide sideways.
CYL_R = 40.6 / 2 + 0.6                                      # 0.6 mm clearance (scan ~1 mm)
cyl = trimesh.creation.cylinder(radius=CYL_R, height=END_U * -1 + UR + 10, sections=180)
cyl.apply_transform(trimesh.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))   # axis along U
cyl.apply_translation([(END_U + UR + 10) / 2, TOP - 40.6 / 2, 0])
m = m.difference(cyl)
m.apply_translation(-m.bounds[0])          # on the bed, at the origin
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "support_wedge.stl")
m.export(out)
ang = math.degrees(math.atan(1.669))
print("support wedge: %.1f x %.1f x %.1f mm, slant %.1f deg to the bottom face, %.1f cm3, watertight %s -> %s"
      % (*m.extents, ang, m.volume / 1000, m.is_watertight, out))
