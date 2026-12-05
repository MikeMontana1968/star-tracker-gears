// polar_level_cap.scad -- latitude spirit-level cap for the star tracker.
//
// Sits on shaft 3's shoulder-bolt head (ISO 7379, measured 9.7 dia x 3.3).
// The bolt is parallel to the polar axis, so a vial held at LAT degrees to the
// bolt is level exactly when the polar axis is raised LAT degrees.
//
// Use: press the cap onto the head (a 6x1.9 magnet in the ceiling pulls the
// ceiling flat onto the head's top face -- that face, not the skirt, sets the
// angle). Turn the cap so the vial points the same way the polar axis points
// (north, seen from above): that is the meridian, where the reading is
// insensitive to how the cap is turned (5 deg off costs 0.1 deg). Tilt the
// tripod head until the bubble centres.
// CAUTION: if the axis is set too LOW, turning the cap well away from north
// can find a false level. Always read it with the vial pointing north.
//
// Print: lying on its flat side as exported (profile face down), no support.
// The bores are horizontal teardrops, so the head seat (the bore's end wall)
// is a vertical wall -- the most accurate surface an FDM print has.
//
// Frame: profile in XY, extruded in Z (0..T). +Y is the bolt axis, away from
// the plate; y = 0 is the head's top face. The vial axis leans LAT toward +X.

LAT       = 33.36;   // Palomar Observatory. Mira Mesa test site 32.93 (0.43 off)
TRIM      = 0;       // deg added to LAT after calibration (+ if the bubble sits
                     // toward the cap end when the axis is truly at LAT)

T         = 14;      // slab thickness (print height)

// bolt head
head_bore = 10.0;    // head measured 9.7; slip fit, the magnet does the holding
skirt     = 3.0;     // < head height 3.3, so the ceiling seats, not the rim
mag_d     = 6.25;    // 6 x 1.9 disc magnet from the set
mag_depth = 2.0;     // 0.1 below the ceiling: glue it in, not proud
cap_w     = 14;
cap_top   = 3.2;

// vial
vial_bore = 9.8;     // vial 9.5 OD x 40
vial_len  = 40.5;
end_wall  = 2.0;     // closed end next to the cap = axial stop
sleeve_w  = 13.8;
y0        = 5.0;     // where the sleeve's axis starts, on the bolt axis
win_len   = 24;      // bubble window, centred on the vial
win_w     = 5;

A  = LAT + TRIM;
Ls = end_wall + vial_len;
$fn = 96;

// 2D teardrop, tip toward +Y, truncated flat at y = r*k (a short bridge)
module tear2d(r, k = 1.16) {
    intersection() {
        union() {
            circle(r = r);
            polygon([[-r * sqrt(0.5), r * sqrt(0.5)], [0, r * sqrt(2)],
                     [ r * sqrt(0.5), r * sqrt(0.5)]]);
        }
        translate([-r - 1, -r - 1]) square([2 * r + 2, r + 1 + r * k]);
    }
}

// horizontal bore from point p (in the profile plane, at mid-thickness),
// running len along direction rotated ang deg from +Y toward +X; tip up (+Z)
module bore(p, ang, len, d) {
    translate([p[0], p[1], T / 2]) rotate([0, 0, -ang]) rotate([90, 0, 0])
        translate([0, 0, -len]) linear_extrude(len) tear2d(d / 2);
}

module sleeve2d(s0, s1) {
    translate([0, y0]) rotate(-A) translate([-sleeve_w / 2, s0])
        square([sleeve_w, s1 - s0]);
}

module profile() {
    union() {
        hull() {
            translate([-cap_w / 2, -skirt]) square([cap_w, skirt + cap_top]);
            sleeve2d(0, 14);
        }
        sleeve2d(0, Ls);
    }
}

difference() {
    linear_extrude(T) profile();

    // head bore (with a 0.4 lead-in) and the magnet pocket in its ceiling
    bore([0, -skirt - 1], 0, skirt + 1, head_bore);
    translate([0, -skirt, T / 2]) rotate([-90, 0, 0])
        cylinder(d1 = head_bore + 0.8, d2 = head_bore, h = 0.4);
    bore([0, -0.01], 0, mag_depth + 0.01, mag_d);

    // vial bore, open at the far end
    v = [sin(A), cos(A)];
    bore([0, y0] + end_wall * v, A, vial_len + 1, vial_bore);

    // bubble window on the side that faces up in use (-n = (-cos A, sin A))
    translate([0, y0, T / 2 - win_w / 2]) rotate([0, 0, -A])
        translate([-sleeve_w, end_wall + (vial_len - win_len) / 2, 0])
            cube([sleeve_w, win_len, win_w]);

    // label, 0.4 deep in the top face over the vial's far end (wall 1.3)
    translate([0, y0, T - 0.4]) rotate([0, 0, -A]) translate([0, Ls - 1.5, 0])
        rotate([0, 0, 90]) linear_extrude(1)
            text(str(round(A * 10) / 10, "°"), size = 4.5,
                 font = "Liberation Sans:style=Bold", halign = "right",
                 valign = "center");
}
