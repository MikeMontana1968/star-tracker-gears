/* figs_mech.js -- the mechanical figures. Every dimension here is taken from
   star_tracker_gears.scad / baseplate_geom.py / build.ps1. Datum: plate top z = 0. */
(function () {
  'use strict';
  var FIG = window.FIG = window.FIG || {};
  var P = ISO.P;
  var SH = [[0, 0], [67.5, 0], [67.5, 67.5], [0, 67.5], [0, -52.5]];
  var LOBE = [26, 20, 20, 20, 34];
  var T = 4.3;                       // plate, as ordered
  var S4 = SH[4];
  function rad(a) { return a * Math.PI / 180; }

  /* ---------- geometry helpers ---------- */
  function hull2(pts) {
    pts = pts.slice().sort(function (a, b) { return a[0] - b[0] || a[1] - b[1]; });
    function cr(o, a, b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); }
    var lo = [], up = [], i, p;
    for (i = 0; i < pts.length; i++) { p = pts[i]; while (lo.length > 1 && cr(lo[lo.length - 2], lo[lo.length - 1], p) <= 0) lo.pop(); lo.push(p); }
    for (i = pts.length - 1; i >= 0; i--) { p = pts[i]; while (up.length > 1 && cr(up[up.length - 2], up[up.length - 1], p) <= 0) up.pop(); up.push(p); }
    lo.pop(); up.pop(); return lo.concat(up);
  }
  var HULL = (function () {
    var pts = [];
    SH.forEach(function (c, i) { for (var a = 0; a < 360; a += 2) pts.push([c[0] + LOBE[i] * Math.cos(rad(a)), c[1] + LOBE[i] * Math.sin(rad(a))]); });
    return hull2(pts);
  })();
  function plateHoles() {
    var out = [[0, 0, 23, 'motor']], r = 31 / Math.SQRT2, i, a;
    [45, 135, 225, 315].forEach(function (d) { out.push([r * Math.cos(rad(d)), r * Math.sin(rad(d)), 3.4, 'mot']); });
    SH.slice(1, 4).forEach(function (s) { out.push([s[0], s[1], 5.5, 'bolt']); });   // Rev C: M5 thread, NOT reamed
    out.push([S4[0], S4[1], 22.4, 'tower']);
    for (i = 0; i < 3; i++) { a = rad(i * 120 + 60); out.push([S4[0] + 17.5 * Math.cos(a), S4[1] + 17.5 * Math.sin(a), 3.4, 'fl']); }
    for (i = 0; i < 4; i++) { a = rad(i * 90 + 45); out.push([S4[0] + 25 * Math.cos(a), S4[1] + 25 * Math.sin(a), 5.5, 'm5']); }
    return out;
  }
  // rounded square, side a, corner radius r, centred
  function rsq(a, r) {
    var out = [], h = a / 2 - r;
    [[1, 1, 0], [-1, 1, 90], [-1, -1, 180], [1, -1, 270]].forEach(function (c) {
      for (var t = 0; t <= 90; t += 15) out.push([c[0] * h + r * Math.cos(rad(c[2] + t)), c[1] * h + r * Math.sin(rad(c[2] + t))]);
    });
    return out;
  }
  function rsqPrism(s, x, y, z, a, r, h, o) { s.prism(rsq(a, r).map(function (p) { return [p[0] + x, p[1] + y]; }), z, h, Object.assign({ smooth: true }, o || {})); }
  function hex2(x, y, af) { var R = af / Math.sqrt(3), out = []; for (var i = 0; i < 6; i++) { var t = Math.PI / 6 + i * Math.PI / 3; out.push([x + R * Math.cos(t), y + R * Math.sin(t)]); } return out; }
  function D2(pts, close) { return 'M' + pts.map(function (p) { return ISO.n(p[0]) + ' ' + ISO.n(p[1]); }).join('L') + (close ? 'Z' : ''); }
  function bb2(pts) { var b = [1e9, 1e9, -1e9, -1e9]; pts.forEach(function (p) { b[0] = Math.min(b[0], p[0]); b[1] = Math.min(b[1], p[1]); b[2] = Math.max(b[2], p[0]); b[3] = Math.max(b[3], p[1]); }); return b; }
  // horizontal cylinder along +x (the +x end is the near one)
  function hcyl(s, x0, y, z, len, r, cls) {
    var A = [], B = [];
    for (var i = 0; i < 40; i++) {
      var t = i * Math.PI / 20;
      A.push(P(x0, y + r * Math.cos(t), z + r * Math.sin(t)));
      B.push(P(x0 + len, y + r * Math.cos(t), z + r * Math.sin(t)));
    }
    var h = hull2(A.concat(B));
    s.raw('<path class="' + (cls || 'm') + '" d="' + D2(h, true) + '"/><path class="' + (cls || 'm') + '" d="' + D2(B, true) + '"/>', bb2(h));
  }
  function flat(s, w, h, svg) { s.raw(svg, [0, 0, w, h]); return { scale: 1, pad: 0 }; }

  /* ---------- parts ---------- */
  function plate(s, o) {
    o = o || {};
    var m = o.mirror ? -1 : 1;           // mirror = the plate turned over, seen from above
    s.prism(HULL.map(function (p) { return [p[0], m * p[1]]; }), -T + (o.dz || 0), T, { smooth: true, cls: o.cls });
    if (o.holes !== false) plateHoles().forEach(function (h) {
      if (o.skip && o.skip.indexOf(h[3]) >= 0) return;
      s.hole(h[0], m * h[1], o.dz || 0, h[2] / 2, T);
    });
  }
  function motorBody(s, dz, o) {
    o = o || {};
    var a = 21, c = 4.5, zt = -T + (dz || 0), oct = [[-a + c, -a], [a - c, -a], [a, -a + c], [a, a - c], [a - c, a], [-a + c, a], [-a, a - c], [-a, -a + c]];
    s.prism(oct, zt - 20, 20, { side: 'f' });
    s.box(-24.5, -7, zt - 15, 3.5, 14, 7);                     // connector on -X, away from S1: into the stand's tab notch
    if (o.top) {
      [[15.5, 15.5], [15.5, -15.5], [-15.5, 15.5], [-15.5, -15.5]].forEach(function (p) { s.hole(p[0], p[1], zt, 1.5, 3); });
      s.cyl(0, 0, zt, 11, 2);
    }
  }
  function motorShaft(s, dz, top) { s.cyl(0, 0, -T + 2 + (dz || 0), 2.5, top - (-T + 2), { cls: 'm' }); }
  function spacer(s, i, z, h) { s.cyl(SH[i][0], SH[i][1], z, 5, h, { hole: 3.25 }); }
  function stageGear(s, i, z, final) {
    var x = SH[i][0], y = SH[i][1];
    s.gear(x, y, z, 120, 1, 5, { hub: 4.75 });
    if (final) { s.gear(x, y, z + 5, 24, 2, 7, { hub: 9, bore: 3.25 }); s.ell(x, y, z + 12, 7.5, 'l'); s.ell(x, y, z + 12, 4.1, 'l'); }   // the flush 696
    else s.gear(x, y, z + 5, 15, 1, 7, { bore: 3.25 });
  }
  function pinion0(s, z) { s.gear(0, 0, z, 15, 1, 7, { bore: 2.7 }); }

  /* ---------- mechanical Rev C: 696ZZ on ISO 7379 shoulder bolts (shafts 1-3) ----------
     From star_tracker_gears.scad wb_* (PRINTING.md "Wheel bearings"). z = plate top.
     The shoulder's end bottoms on an M5 washer (1.0) on the plate; the head is a fixed
     top stop. Inner races + spacers stand still; the gear turns on the outer races. */
  var WB = [null,
    { gz: 2,   brg: [1],      sp: 0,   sh: 14, top: 14,   stack: [[14, 0.7, 'm', 5]] },                       // 0.7 of 6x10 shims
    { gz: 8.5, brg: [7.5],    sp: 6.5, sh: 20, top: 20.5, stack: [[20.5, 0.2, 'm', 5]] },
    { gz: 15,  brg: [15, 22], sp: 14,  sh: 30, top: 27,   stack: [[27, 3.8, 'f', 4.25], [30.8, 0.2, 'm', 5]] } // collar + shim
  ];
  function headZ(i) { return 1 + WB[i].sh; }                       // head underside
  function brg696(s, x, y, z) { s.cyl(x, y, z, 7.5, 5, { cls: 'm', rings: [6.6, 4.1], hole: 3, depth: 5 }); }
  function m5washer(s, x, y, z) { s.cyl(x, y, z, 5, 1, { cls: 'm', hole: 2.65 }); }
  // shoulder bolt, shoulder END at z (the head is L above it)
  function sbolt(s, x, y, z, L, o) {
    o = o || {};
    if (!o.noThread) { s.cyl(x, y, z - 9.5, 2.5, 9.5, { cls: 'm' }); s.threads(x, y, z - 9.5, z, 2.5); }
    if (!o.headOnly) s.cyl(x, y, z, 3, L, { cls: 'm' });
    s.cyl(x, y, z + L, 5, 4.5, { cls: 'm' });
    s.socket(x, y, z + L + 4.5, 1.75);
  }
  // under the plate: washer + M5 nylock
  function underNut(s, x, y, dz) {
    dz = dz || 0;
    s.nut(x, y, -T - 6 + dz, 8, 5, 2.5);
    s.cyl(x, y, -T - 1 + dz, 5, 1, { cls: 'm', hole: 2.65 });
  }
  // what is visible of one assembled stack, low part (washer, spacer, proud race)
  function stackLow(s, i) {
    var x = SH[i][0], y = SH[i][1], w = WB[i];
    m5washer(s, x, y, 0);
    if (w.sp) s.cyl(x, y, 1, 5, w.sp, { hole: 3.25 });
    if (i < 3) s.cyl(x, y, w.brg[0], 7.5, w.gz - w.brg[0], { cls: 'm' });   // the 1 mm the 696 stands proud
  }
  // top part: shims / collar, then the head
  function stackTop(s, i) {
    var x = SH[i][0], y = SH[i][1];
    WB[i].stack.forEach(function (p) { s.cyl(x, y, p[0], p[3], p[1], { cls: p[2], hole: 3 }); });
    sbolt(s, x, y, 1, WB[i].sh, { headOnly: true, noThread: true });
  }
  // Rev B lower half: spigot tube z -21..-10.8, clamp disc 41 x 6.5 up to the
  // plate underside at -4.3
  var ZT = -T;                        // top of the lower half
  function towerLower(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1];
    s.cyl(x, y, -21 + dz, 11, 21 - 10.8);
    s.cyl(x, y, -10.8 + dz, 20.5, 6.5);
    if (o.face) {                       // the plate-facing face
      s.hole(x, y, ZT + dz, 2.9, 3);
      for (var i = 0; i < 3; i++) { var a = rad(i * 120); s.hole(x + 8 * Math.cos(a), y + 8 * Math.sin(a), ZT + dz, 1.6, 3); }
      for (i = 0; i < 3; i++) { a = rad(i * 120 + 60); s.hole(x + 17.5 * Math.cos(a), y + 17.5 * Math.sin(a), ZT + dz, 1.35, 3); }
    }
  }
  function towerUpper(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1];
    s.cyl(x, y, dz, 22, 4);
    for (var i = 0; i < 3; i++) { var a = rad(i * 120 + 60); if (!o.noFl) s.hole(x + 17.5 * Math.cos(a), y + 17.5 * Math.sin(a), 4 + dz, 1.7, 3); }
    s.cyl(x, y, 4 + dz, 11, 10);
    if (o.bearing) s.cyl(x, y, 14 + dz, 8.25, 0.01, { rings: [7.1, 4.2], hole: 2.5 });
    else s.hole(x, y, 14 + dz, 8.25, 5);
  }
  function hubLower(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1];
    s.cyl(x, y, 15 + dz, 22, 6.5);
    for (var i = 0; i < 6; i++) { var a = rad(i * 60); s.hole(x + 18 * Math.cos(a), y + 18 * Math.sin(a), 21.5 + dz, 1.35, 2); }
    s.cyl(x, y, 21.5 + dz, 11, 4.5, { hole: o.shaft ? null : 2.6 });
  }
  // Rev D (2026-11-30): teeth stay 5 mm; the body inside them is 8 mm, so the
  // face is at 29.5, with the raised 24 h dial in its outer 1" (r 67.1..92)
  function wheel96(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1], zf = 29.5 + dz;
    s.gear(x, y, 21.5 + dz, 96, 2, 5, { bolts: [6, 18], bore: 11 });
    s.cyl(x, y, 26.5 + dz, 92.5, 3, { hole: 11, rings: [67.1] });
    for (var i = 0; i < 6; i++) { var a = rad(i * 60); s.hole(x + 18 * Math.cos(a), y + 18 * Math.sin(a), zf, 1.6, 2); }
    if (o.dial !== false) {
      for (var q = 0; q < 96; q++) {                                  // ticks: hour long, 15 min short
        var b = rad(q * 3.75 + 90), r1 = q % 4 ? 87 : 79.5, c = q % 4 ? 'lt' : 'l';
        if (q === 0) continue;
        s.line([x + r1 * Math.cos(b), y + r1 * Math.sin(b), zf], [x + 92 * Math.cos(b), y + 92 * Math.sin(b), zf], c);
      }
      var h = rad(90);                                                 // HOME arrow, pointing at shaft 3 (+Y)
      s.poly([[x + 92 * Math.cos(h), y + 92 * Math.sin(h), zf], [x - 8, y + 76, zf], [x + 8, y + 76, zf]], 'k');
    }
  }
  function hubUpper(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1];
    var zt = 39.5 + dz;                // Rev B: 10 mm thick; Rev D: on the 29.5 face, heads in 3 mm counterbores
    s.cyl(x, y, 29.5 + dz, 22, 10);
    for (var i = 0; i < 6; i++) { var a = rad(i * 60); if (o.heads) { s.hole(x + 18 * Math.cos(a), y + 18 * Math.sin(a), zt, 3.1, 0.4); s.socket(x + 18 * Math.cos(a), y + 18 * Math.sin(a), zt, 1.3); } else s.hole(x + 18 * Math.cos(a), y + 18 * Math.sin(a), zt, 3.1, 3); }
    s.hole(x, y, zt, 3.3, 4);
  }
  function camera(s, z) {
    var x = S4[0], y = S4[1];
    s.box(x - 10, y - 10, z, 20, 20, 11);              // mount buckle
    s.box(x - 31, y - 16.5, z + 11, 62, 33, 45);        // HERO6, 62 x 33 x 45
    s.vcirc(x - 13, y + 16.5, z + 36, 9.5, 'y', 'f');
    s.vcirc(x - 13, y + 16.5, z + 36, 6, 'y', 'sh');
    s.cyl(x + 18, y - 4, z + 56, 4, 1.5);
  }
  function bracket(s, dz, o) {
    o = o || {}; dz = dz || 0;
    var x = S4[0], y = S4[1];
    if (o.board !== false) s.box(x - 10, y - 7.5, -41.6 + dz, 20, 15, 1.6, { cls: 'pcbf' });
    s.cyl(x, y, -40 + dz, 15, 29.2, { hole: 11.15, depth: 8 });
  }

  /* ---------- the assembled machine, in painter's order ---------- */
  // lvl: 1 S1 | 2 pinion | 3 S2 | 4 S3 | 5 tower | 6 hub+shaft | 7 wheel+upper hub | 8 camera
  function machine(s, lvl, o) {
    o = o || {};
    if (lvl >= 9) bracket(s, 0);
    motorBody(s, 0);
    plate(s, { skip: lvl >= 5 ? ['tower', 'fl'] : [] });
    motorShaft(s, 0, 9.5);
    if (lvl >= 5) { towerUpper(s, 0, { bearing: lvl < 6 }); }
    if (lvl >= 5) { for (var i = 0; i < 3; i++) { var a = rad(i * 120 + 60); s.cyl(S4[0] + 17.5 * Math.cos(a), S4[1] + 17.5 * Math.sin(a), 4, 2.75, 3, { cls: 'm' }); s.socket(S4[0] + 17.5 * Math.cos(a), S4[1] + 17.5 * Math.sin(a), 7, 1.3); } }
    // Rev C: each shaft goes in as a whole stack (washer, bearing gear, shims,
    // shoulder bolt), so an empty shaft is just its 5.5 hole.
    if (lvl >= 1) { stackLow(s, 1); stageGear(s, 1, 2); }
    if (lvl >= 2) pinion0(s, 2);
    if (lvl >= 1) stackTop(s, 1);
    if (lvl >= 3) { stackLow(s, 2); stageGear(s, 2, 8.5); stackTop(s, 2); }
    if (lvl >= 6) hubLower(s, 0, { shaft: true });
    if (lvl >= 4) { stackLow(s, 3); s.gear(0, 67.5, 15, 120, 1, 5, { hub: 4.75 }); }
    if (lvl >= 7) wheel96(s, 0);
    if (lvl >= 4) { s.gear(0, 67.5, 20, 24, 2, 7, { hub: 9, bore: 3.25 }); s.ell(0, 67.5, 27, 7.5, 'l'); stackTop(s, 3); }
    if (lvl >= 7) hubUpper(s, 0, { heads: true });
    if (lvl >= 8) camera(s, 36.5);
  }

  /* ================= FIGURES ================= */
  FIG.cover = function (s) { machine(s, 9); return { w: 560 }; };

  FIG.plate_top = function (s) {
    plate(s);
    s.label([0, 0, 0], 'S0  motor', -40, -52);
    s.label([67.5, 0, 0], 'S1', -46, 20);
    s.label([67.5, 67.5, 0], 'S2', 0, 40);
    s.label([0, 67.5, 0], 'S3', 46, 22);
    s.label([0, -52.5, 0], 'S4  output', 30, -62);
    s.label([15, -35, 0], 'TOP', 0.01, 0, { bare: true, size: 15, cls: 'cnt' });
    s.rot(33.75, 33.75, 0.2, 22, 'ccw', [-60, 200]);
    return { w: 440 };
  };

  // Rev C step 2: the three shoulder bolts, shoulder lengths, and a 696
  FIG.bolts = function (s) {
    [14, 20, 30].forEach(function (L, i) {
      var x = -i * 34, y = i * 34;
      sbolt(s, x, y, 0, L);
      s.dim([x - 3, y + 3, 0], [x - 3, y + 3, L], L + ' mm', i === 2 ? -34 : 30);
      s.label([x, y, -9.5], 'S' + (i + 1), 0, 24, { dot: false, size: 13, cls: 'cnt', bare: true });
    });
    brg696(s, 60, 50, 0);
    s.label([60, 57.5, 2.5], '696ZZ\n6 x 15 x 5', 64, 4);
    return { w: 380 };
  };

  // Rev C step 3: a stage gear upside down, the 696 pressed into its 120T face
  FIG.brg_press = function (s) {
    s.gear(0, 0, 0, 15, 1, 7, { bore: 3.25 });
    s.gear(0, 0, 7, 120, 1, 5, { hub: 4.75 });
    s.hole(0, 0, 12, 7.7, 4);
    s.guide([0, 0, 12], [0, 0, 34]);
    brg696(s, 0, 0, 34);
    s.arrow([0, 0, 40], 'down', 30, 4);
    s.label([0, 7.5, 36], '696ZZ: 4 mm in,\n1 mm proud', 92, -6);
    s.label([0, 61, 9], '120T face UP', 70, 30);
    return { w: 400 };
  };
  // the final gear right way up: a second 696 into the 24T's top face
  FIG.brg_press3 = function (s) {
    s.gear(0, 0, 0, 120, 1, 5, { hub: 4.75 });
    s.gear(0, 0, 5, 24, 2, 7, { hub: 9, bore: 3.25 });
    s.hole(0, 0, 12, 7.7, 5);
    s.guide([0, 0, 12], [0, 0, 32]);
    brg696(s, 0, 0, 32);
    s.arrow([0, 0, 38], 'down', 30, 4);
    s.label([0, 7.5, 34], 'top 696: flush', 80, -6);
    s.label([0, 61, 2], 'and one flush in the\n120T underside', 70, 34);
    return { w: 400 };
  };

  // one shaft's whole stack, exploded: nut and washer below, washer on the
  // plate, gear, top stack and bolt above. Painter's order: under the plate first.
  function explode(s, i, lvlBefore, gearFn, lift) {
    var x = SH[i][0], y = SH[i][1], w = WB[i], k;
    underNut(s, x, y, -24);
    s.guide([x, y, -T - 30], [x, y, -T]);
    s.arrow([x, y, -T - 40], 'up', 24, 6);
    machine(s, lvlBefore);
    m5washer(s, x, y, 0);
    if (w.sp) s.cyl(x, y, 1 + lift * 0.35, 5, w.sp, { hole: 3.25 });
    s.guide([x, y, 1], [x, y, w.gz + lift]);
    gearFn(w.gz + lift);
    k = w.top + lift + 10;
    w.stack.forEach(function (p) { s.cyl(x, y, p[0] - w.top + k, p[3], p[1], { cls: p[2], hole: 3 }); });
    sbolt(s, x, y, 1 + lift * 2.2 + 16, w.sh);
    s.arrow([x, y, 1 + lift * 2.2 + 16 + w.sh + 8], 'down', 30, 4);
  }

  FIG.s1 = function (s) {
    explode(s, 1, 0, function (z) { stageGear(s, 1, z); }, 22);
    s.callouts([
      { pt: [67.5, 5, 14 + 32], text: 'shims: 0.3 end play', side: 'R' },
      { pt: [67.5, 0, -T - 30], text: 'washer + M5 nylock,\nfinger-tight', side: 'R' },
      { pt: [67.5 + 55, 0, 24], text: 'stage gear,\n696 side DOWN', side: 'L' },
      { pt: [67.5, -5, 0.5], text: 'M5 washer on the plate', side: 'L' }
    ]);
    return { w: 470 };
  };

  FIG.pinion = function (s) {
    machine(s, 1);
    pinion0(s, 30);
    s.guide([0, 0, 9.5], [0, 0, 30]);
    s.arrow([0, 0, 44], 'down', 32, 4);
    s.bubble([0, 0, 4], [-150, -40], 70, function (b) {
      b.raw('<rect class="f" x="0" y="0" width="70" height="50"/><rect class="f" x="70" y="0" width="50" height="70"/>' +
        '<path class="dl" d="M-14 50H134"/><path class="ar" d="M92 88l8 -12 8 12z" transform="translate(0,-4)"/>' +
        '<text class="tx" x="35" y="30" font-size="13" text-anchor="middle">120T</text><text class="tx" x="95" y="40" font-size="13" text-anchor="middle">15T</text>' +
        '<text class="tx" x="60" y="100" font-size="14" text-anchor="middle">flush</text>', [-14, -6, 134, 104]);
    });
    return { w: 470 };
  };

  FIG.s2 = function (s) {
    explode(s, 2, 2, function (z) { stageGear(s, 2, z); }, 22);
    s.callouts([{ pt: [67.5, 67.5 + 5, 1 + 22 * 0.35 + 3], text: 'printed spacer 6.5', side: 'R' }]);
    return { w: 470 };
  };

  FIG.s3 = function (s) {
    explode(s, 3, 3, function (z) {
      s.gear(0, 67.5, z, 120, 1, 5, { hub: 4.75 });
      s.cyl(0, 67.5, z + 5, 4.25, 2, { hole: 3 });              // 2.0 inner-race spacer, between the bearings
      s.gear(0, 67.5, z + 5, 24, 2, 7, { hub: 9, bore: 3.25 });
      s.ell(0, 67.5, z + 12, 7.5, 'l');
    }, 22);
    s.callouts([
      { pt: [0, 67.5 + 4.25, 61], text: 'collar 3.8 + 0.2 shim', side: 'R' },
      { pt: [0, 67.5 + 18, 46], text: '24T coarse up', side: 'R' },
      { pt: [0, 67.5 + 5, 1 + 22 * 0.35 + 6], text: 'printed spacer 14.0', side: 'R' }
    ]);
    return { w: 470 };
  };

  FIG.motor_trim = function (s) {
    motorBody(s, 0, { top: true });
    s.cyl(0, 0, -T + 2, 2.5, 22, { cls: 'm' });
    s.dim([0, 0, -T], [0, 0, 9.5], '13.8 mm', -38);
    s.line([-7, -7, 9.5], [7, 7, 9.5], 'cut');
    s.label([0, 0, 9.5], 'cut here', 60, -14);
    s.label([0, 0, 15], 'D-flat must reach\nthe pinion zone', -64, -26);
    return { w: 330 };
  };

  FIG.motor_mount = function (s) {
    motorBody(s, -34, { top: true });
    motorShaft(s, -34, 9.5 - 34);
    plate(s);
    [[15.5, 15.5], [15.5, -15.5], [-15.5, 15.5], [-15.5, -15.5]].forEach(function (p) {
      s.guide([p[0], p[1], -T - 34], [p[0], p[1], 12]);
    });
    [[15.5, 15.5], [15.5, -15.5], [-15.5, 15.5], [-15.5, -15.5]].forEach(function (p) { s.screw(p[0], p[1], 14, 8, { flat: true }); });
    s.arrow([0, 0, -T - 30], 'up', 38, 6);
    s.count([-15.5, 15.5, 22], '4x', 26, -14);
    s.label([-24.5, 0, -T - 34 - 11], 'connector on the -X side,\naway from S1', -70, 30);
    return { w: 440 };
  };

  FIG.turn = function (s) {
    machine(s, 4);
    s.rot(67.5, 0, 10, 66, 'ccw', [-40, 70]);
    return { w: 470 };
  };

  // a slice of plate around S4, so views without the whole plate show the gap
  function plateSlice(s, dz) { s.cyl(S4[0], S4[1], -T + (dz || 0), 30, T, { hole: 11.2, depth: T }); }

  // Rev B: dowels stand in the lower half's disc face, ready for the plate
  FIG.tower_dowels = function (s) {
    towerLower(s, 0, { face: true });
    for (var i = 0; i < 3; i++) {
      var a = rad(i * 120), x = S4[0] + 8 * Math.cos(a), y = S4[1] + 8 * Math.sin(a);
      s.guide([x, y, ZT], [x, y, 14]);
      s.cyl(x, y, 14, 1.45, 11.9, { cls: 'm' });
    }
    s.arrow([S4[0] + 8, S4[1], 30], 'down', 26, 2);
    s.count([S4[0] + 8, S4[1], 32], '3x', 60, -4);
    s.label([S4[0], S4[1] + 20.5, -8], 'disc face UP', 70, 16);
    return { w: 300 };
  };

  FIG.bearings = function (s) {
    // lower half: bearing goes UP into the pocket in its bottom face
    s.bearing(S4[0], S4[1], -52);
    s.arrow([S4[0], S4[1], -52], 'up', 30, 34);
    s.guide([S4[0], S4[1], -47], [S4[0], S4[1], -21]);
    towerLower(s, 0);
    // upper half, drawn above: bearing DOWN into its top face
    towerUpper(s, 26, { bearing: false });
    s.guide([S4[0], S4[1], 40], [S4[0], S4[1], 58]);
    s.bearing(S4[0], S4[1], 58);
    s.arrow([S4[0], S4[1], 63], 'down', 30, 2);
    s.label([S4[0], S4[1] - 20.5, -8], 'LOWER', -60, 0);
    s.label([S4[0], S4[1] - 22, 28], 'UPPER', -60, 0);
    return { w: 300 };
  };

  // Rev B: lower half under, plate between, upper half on top, 3 x M3x14 down
  FIG.tower_mount = function (s) {
    towerLower(s, -36, { face: true });
    for (var i = 0; i < 3; i++) { var a = rad(i * 120); s.cyl(S4[0] + 8 * Math.cos(a), S4[1] + 8 * Math.sin(a), ZT - 36, 1.45, 7.9, { cls: 'm' }); }
    s.guide([S4[0], S4[1], ZT - 36], [S4[0], S4[1], -T]);
    s.arrow([S4[0], S4[1], -52], 'up', 26, 26);
    plate(s, { skip: [] });
    towerUpper(s, 26, { bearing: true });
    s.guide([S4[0], S4[1], 0], [S4[0], S4[1], 26]);
    for (i = 0; i < 3; i++) {
      var b = rad(i * 120 + 60), x = S4[0] + 17.5 * Math.cos(b), y = S4[1] + 17.5 * Math.sin(b);
      s.guide([x, y, 30], [x, y, 58]);
      s.screw(x, y, 72, 14);
    }
    s.arrow([S4[0], S4[1], 56], 'down', 26, 2);
    s.count([S4[0] + 17.5, S4[1], 76], '3x', 60, -10);
    s.label([S4[0] + 20.5, S4[1], -40], 'lower half,\ndowels up', 70, 20);
    return { w: 440 };
  };

  FIG.shaft_cut = function (s) {
    hcyl(s, 0, 0, 0, 55, 2.5, 'm');
    hcyl(s, 55, 0, 0, 10, 2.5, 'ft');
    s.line([55, -6, 0], [55, 6, 0], 'cut');
    s.dim([0, 0, 3], [55, 0, 3], '55 mm', 14);
    s.label([60, 0, -2.5], 'waste 10', 20, 26);
    return { w: 360 };
  };

  FIG.hub_shaft = function (s) {
    towerLower(s, 0); plateSlice(s); towerUpper(s, 0, { bearing: true });
    s.cyl(S4[0], S4[1], 24, 3.6, 1, { hole: 2.6 });
    s.label([S4[0], S4[1] + 3.6, 24.5], 'printed washer', 76, 4);
    hubLower(s, 20);
    s.cyl(S4[0], S4[1], 58, 2.5, 55, { cls: 'm' });
    s.guide([S4[0], S4[1], 14], [S4[0], S4[1], 24]);
    s.arrow([S4[0], S4[1], 116], 'down', 34, 2);
    s.label([S4[0] - 22, S4[1], 38.5], 'grub: finger-tight\nfor now', -80, 6);
    return { w: 330 };
  };

  FIG.cap = function (s) {
    towerLower(s, 0); plateSlice(s); towerUpper(s, 0, { bearing: true });
    s.cyl(S4[0], S4[1], -33, 2.5, 12, { cls: 'm' });
    s.cyl(S4[0], S4[1], -62, 4.5, 9, { hole: 2.6 });
    s.cyl(S4[0], S4[1], -80, 3, 2.5, { cls: 'm' });
    s.guide([S4[0], S4[1], -77.5], [S4[0], S4[1], -62]);
    s.arrow([S4[0], S4[1], -64], 'up', 28, 22);
    s.label([S4[0], S4[1] + 3, -79], 'magnet 6 x 2.5\ndiametric', 70, 8);
    s.label([S4[0], S4[1] + 4.5, -58], 'magnet cap', 74, -4);
    return { w: 320 };
  };
  FIG.cap_gauge = function (s) {
    s.cyl(S4[0], S4[1], -21, 11, 10.2);
    s.cyl(S4[0], S4[1], -37, 4.5, 9);
    s.cyl(S4[0], S4[1], -28, 2.5, 7, { cls: 'm' });
    s.dim([S4[0] - 11, S4[1] - 11, -21], [S4[0] - 11, S4[1] - 11, -37], '16.0', -34);
    return { w: 230 };
  };

  // Rev D: the dial index. A cap over shaft 3's shoulder-bolt head (head top
  // 35.5, never turns), arm towards the output axis, blade at r 90 over the ticks
  function dialPointer(s, dz, at) {
    dz = dz || 0; at = at || SH[3];
    var x = at[0], y = at[1];
    s.cyl(x, y, 31.5 + dz, 7.2, 6);
    s.prism([[x - 4, y], [x + 4, y], [x + 0.8, y - 29], [x - 0.8, y - 29]], 34 + dz, 3.5);
    s.box(x - 0.6, y - 30, 32 + dz, 1.2, 4, 5.5);
  }
  FIG.pointer = function (s) {
    var x = SH[3][0], y = SH[3][1];
    wheel96(s, 0);
    s.gear(x, y, 20, 24, 2, 7, { hub: 9, bore: 3.25 });
    s.cyl(x, y, 27, 4.25, 4, { cls: 'f', hole: 3 });
    s.cyl(x, y, 31, 5, 4.5, { cls: 'm' }); s.socket(x, y, 35.5, 1.75);
    s.guide([x, y, 36], [x, y, 48]);
    dialPointer(s, 18);
    s.arrow([x + 12, y, 60], 'down', 14, 4);
    s.label([x + 7, y, 52], 'dial_pointer:\npush over the head', 70, -14);
    s.label([x, y - 30, 50], 'blade over the\nHOME arrow', -96, -10);
    s.label([S4[0], S4[1] + 84, 29.5], 'HOME', -70, 22, { cls: 'cnt', size: 14 });
    return { w: 420 };
  };

  FIG.wheel = function (s) {    towerLower(s, 0); plateSlice(s); towerUpper(s, 0, { bearing: true });
    hubLower(s, 0, { shaft: true });
    wheel96(s, 16);
    s.guide([S4[0], S4[1], 45.5], [S4[0], S4[1], 47]);
    s.nut(S4[0], S4[1], 50, 11.1, 5.6, 3.3);
    s.arrow([S4[0], S4[1], 48], 'up', 22, 4);
    hubUpper(s, 40);
    for (var i = 0; i < 2; i++) { var a = rad(i * 60); s.guide([S4[0] + 18 * Math.cos(a), S4[1] + 18 * Math.sin(a), 79.5], [S4[0] + 18 * Math.cos(a), S4[1] + 18 * Math.sin(a), 98]); }
    for (i = 0; i < 6; i++) { a = rad(i * 60); s.screw(S4[0] + 18 * Math.cos(a), S4[1] + 18 * Math.sin(a), 118, 20); }
    s.count([S4[0] + 18, S4[1], 124], '6x', 70, -12);
    s.label([S4[0] + 5, S4[1] + 5, 53], '1/4"-20 nut', -96, 8);
    s.label([S4[0] + 70, S4[1] + 20, 45.5], '96T, dial up', 40, 10, { cls: 'cnt', size: 15 });
    return { w: 460 };
  };

  // since 2026-11-17: the 23.5 square breakout glues into a 24.0 recess in a
  // square foot under the bracket; it bears on a 1.7 ledge only (open floor)
  FIG.as5600 = function (s) {
    var x = S4[0], y = S4[1];
    plate(s, { holes: false, cls: 'f' });
    towerLower(s, 0);
    s.box(x - 13.75, y - 13.75, -41.6 - 34, 27.5, 27.5, 3.2);             // square foot
    s.cyl(x, y, -40 - 34 + 1.6, 15, 29.2 - 1.6, { hole: 11.15, depth: 8 });
    s.guide([x, y, -45], [x, y, -21]);
    s.arrow([x, y, -80], 'up', 30, 4);
    s.box(x - 11.75, y - 11.75, -112, 23.5, 23.5, 1.6, { cls: 'pcbf' });
    s.box(x - 2.5, y - 2.5, -110.4, 5, 5, 1.2, { cls: 'kd2' });             // the chip, facing up
    for (var i = 0; i < 4; i++) { var a = rad(i * 90 + 45); s.guide([x + 16 * Math.cos(a), y + 16 * Math.sin(a), -110.4], [x + 16 * Math.cos(a), y + 16 * Math.sin(a), -75.6]); }
    s.label([x, y + 11.75, -111], 'AS5600, chip UP:\nglue into the recess', 90, 10);
    s.label([x + 20.5, y, -10.8], 'push up until it stops\non the disc', 90, -8);
    return { w: 380 };
  };

  FIG.wedge = function (s) {
    s.box(-45, -97.5, -80, 90, 90, 8);
    s.hole(S4[0], S4[1], -72, 21, 8);
    bracket(s, 0);
    towerLower(s, 0);
    plate(s);
    for (var i = 0; i < 4; i++) {
      var a = rad(i * 90 + 45), x = S4[0] + 25 * Math.cos(a), y = S4[1] + 25 * Math.sin(a);
      s.guide([x, y, 0], [x, y, 20]);
      s.screw(x, y, 22, 14, { d: 5 });
    }
    s.count([S4[0] + 25, S4[1], 30], '4x M5', 70, -8);
    s.label([S4[0] + 30, S4[1] + 45, -76], 'your wedge adapter', 70, 26);
    return { w: 420 };
  };

  FIG.camera = function (s) {
    towerUpper(s, 0, { noFl: true });
    hubLower(s, 0, { shaft: true }); wheel96(s, 0); hubUpper(s, 0, { heads: true });
    s.guide([S4[0], S4[1], 39.5], [S4[0], S4[1], 50]);
    s.cyl(S4[0], S4[1], 50, 15.9, 8.9, { hole: 3.3 });                       // gopro_base_adapter: 1.25" x 0.35"
    s.label([S4[0] + 15.9, S4[1], 54], 'gopro_base_adapter', 96, 6);
    s.guide([S4[0], S4[1], 58.9], [S4[0], S4[1], 70]);
    s.screw(S4[0], S4[1], 72, 10, { d: 6.35, hr: 5.5, hh: 1.2 });
    camera(s, 86);
    s.arrow([S4[0] - 31, S4[1] - 16.5, 154], 'down', 30, 4);
    s.label([S4[0], S4[1], 66], '1/4"-20, 10 mm max\nbelow the platform top', -110, 10);
    return { w: 400 };
  };

  /* ---------- bench / tripod stand and the controller box (scad ms_*, pb_*, pl_*) ---------- */
  var TUBE = 49.2, TUBE_IN = 42.8, TUBE_H = 76.2, BOSS = 18.4;
  function tube(s, zFoot) {
    rsqPrism(s, 0, 0, zFoot, TUBE, 3, TUBE_H);
    s.poly(rsq(TUBE_IN, 0.5).map(function (p) { return [p[0], p[1], zFoot + TUBE_H]; }), 'l');
  }
  function upScrews(s, z, drop) {
    [[-1, -1], [1, -1], [-1, 1], [1, 1]].forEach(function (c) {
      var x = c[0] * BOSS, y = c[1] * BOSS;
      s.guide([x, y, z - drop + 12], [x, y, z]);
      s.screw(x, y, z - drop, 12, { up: true });
    });
  }

  // the tube slides up over the motor until its rim meets the plate's underside
  FIG.stand_tube = function (s) {
    tube(s, -T - TUBE_H - 34);
    s.arrow([0, 0, -T - 34 - 4], 'up', 30, 4);
    motorBody(s, 0);
    plate(s, { holes: false });
    s.label([-TUBE / 2, 0, -T - 34 - 16], 'tab notch on the far (-X) side,\nover the motor connector', -90, 40);
    s.label([TUBE / 2, 0, -T - 34 - 60], '42.8 inside, 76.2 long', 90, 10);
    return { w: 400 };
  };

  // the 170 bench base: tube drops into its 10 mm socket, 4 x M3x12 up into the bosses
  FIG.stand_base = function (s) {
    s.cyl(0, 0, 0, 85, 5);
    rsqPrism(s, 0, 0, 0, 56.1, 3.5, 15);
    s.poly(rsq(49.7, 3.25).map(function (p) { return [p[0], p[1], 15]; }), 'l');
    s.guide([TUBE / 2 - 3, TUBE / 2 - 3, 15], [TUBE / 2 - 3, TUBE / 2 - 3, 40]);
    tube(s, 40);
    s.arrow([0, 0, 40 + TUBE_H + 8], 'down', 30, 4);
    s.label([0, 85, 2], 'stand_base, 170 across', 60, 20);
    return { w: 270 };
  };

  // the tripod base: glue the 1/4"-20 nut into the top pocket first
  FIG.tripod_base = function (s) {
    upScrews(s, 0, 26);
    s.cyl(0, 0, 0, 39.9, 8.06);
    s.poly(hex2(0, 0, 11.5).map(function (p) { return [p[0], p[1], 8.06]; }), 'l');
    s.hole(0, 0, 8.06, 3.4, 8.06);
    s.guide([0, 0, 8.06], [0, 0, 26]);
    s.nut(0, 0, 26, 11.1, 5.6, 3.3);
    s.arrow([0, 0, 33], 'down', 22, 4);
    s.poly(rsq(TUBE, 3).map(function (p) { return [p[0], p[1], 8.07]; }), 'dl');
    s.label([5.5, 0, 29], '1/4"-20 nut: glue it in', 90, -10);
    s.label([0, 39.9, 3], 'stand_base_tripod\n79.8 across, 8 thick', 60, 24);
    s.label([0, 0, -26], 'tripod screw comes up\nthrough the 2.2 floor', -96, 10);
    s.count([BOSS, BOSS, -30], '4x', 50, 20);
    return { w: 270 };
  };

  // the box against the tube's -X face; its ears hug the tube's sides
  FIG.box_mount = function (s) {
    var x0 = -TUBE / 2 - 0.25 - 165, zb = -T - 41.2;
    s.box(-26.6, -27.85, zb + 2, 22, 3, 35.6);                    // far ear
    s.box(x0, -55, zb, 165, 110, 37.6);
    s.box(x0, -55, zb + 37.6, 165, 110, 3.6, { cls: 'f' });
    tube(s, -T - TUBE_H);
    s.box(-26.6, 24.85, zb + 2, 22, 3, 35.6);                     // near ear
    plate(s, { holes: false });
    s.label([-15, 27.85, zb + 20], 'ear: M3x8 into the tube wall\n(drill it 2.5), or glue', 100, 20);
    s.label([x0 + 80, 55, zb + 40], 'lid top flush with the\nplate underside', 60, 50);
    return { w: 460 };
  };

  // the lid: acrylic panel pressed up into the frame on a bead of silicone
  FIG.box_lid = function (s) {
    s.box(0, 0, 0, 165, 110, 37.6);
    s.box(11, 5, 62, 139, 100, 3, { cls: 'f' });
    s.arrow([80, 55, 70], 'up', 22, 6);
    s.box(0, 0, 96, 165, 110, 1.6);
    s.poly([[18.7, 12.7], [142.3, 12.7], [142.3, 97.3], [18.7, 97.3]].map(function (p) { return [p[0], p[1], 97.6]; }), 'l');
    [[6.5, 6.5], [6.5, 103.5]].forEach(function (p) { s.guide([p[0], p[1], 37.6], [p[0], p[1], 97.6]); s.screw(p[0], p[1], 112, 12); });
    s.label([150, 105, 63.5], 'clear panel 139 x 100 x 3.0', 70, 10);
    s.label([150, 110, 97], 'pcb_lid frame', 70, -10);
    s.label([0, 6.5, 112], '2 x M3x12, far end', -90, -10);
    s.label([165, 55, 30], 'tube end: 2 x M3x8\nin sideways', 80, 20);
    return { w: 460 };
  };

  /* ---------- hardware for the bags ---------- */
  FIG.hw_m3x8 = function (s) { s.screw(0, 0, 0, 8); return { w: 70, max: 7 }; };
  FIG.hw_m3x14 = function (s) { s.screw(0, 0, 0, 14); return { w: 70, max: 7 }; };
  FIG.hw_m3x20 = function (s) { s.screw(0, 0, 0, 20); return { w: 70, max: 7 }; };
  FIG.hw_m3x8f = function (s) { s.screw(0, 0, 0, 8, { flat: true }); return { w: 70, max: 7 }; };
  FIG.hw_m3x6 = function (s) { s.screw(0, 0, 0, 6); return { w: 70, max: 7 }; };
  FIG.hw_grub = function (s) { s.grub(0, 0, 0, 4); return { w: 40, max: 7 }; };
  FIG.hw_nut = function (s) { s.nut(0, 0, 0, 5.5, 2.4, 1.5); return { w: 56, max: 7 }; };
  FIG.hw_qnut = function (s) { s.nut(0, 0, 0, 11.1, 5.6, 3.3); return { w: 80, max: 6 }; };
  FIG.hw_shim = function (s) { s.cyl(0, 0, 0, 5, 0.5, { cls: 'm', hole: 2.5 }); return { w: 70, max: 7 }; };
  FIG.hw_nail = function (s) { s.nail(0, 0, 0, 34); return { w: 50, max: 3.4 }; };
  FIG.hw_shaft = function (s) { s.cyl(0, 0, 0, 2.5, 55, { cls: 'm' }); return { w: 40, max: 2.2 }; };
  FIG.hw_625 = function (s) { s.bearing(0, 0, 0); return { w: 90, max: 6 }; };
  FIG.hw_magnet = function (s) { s.cyl(0, 0, 0, 3, 2.5, { cls: 'm' }); return { w: 60, max: 8 }; };
  FIG.hw_dowel = function (s) { s.cyl(0, 0, 0, 1.45, 7.6, { cls: 'm' }); return { w: 30, max: 6 }; };
  FIG.hw_m5 = function (s) { s.screw(0, 0, 0, 16, { d: 5 }); return { w: 60, max: 4.2 }; };
  FIG.hw_m3x12 = function (s) { s.screw(0, 0, 0, 12); return { w: 70, max: 7 }; };
  // Rev C gear shafts
  FIG.hw_sbolt = function (s) { sbolt(s, 0, 0, 0, 20); return { w: 70, max: 3.6 }; };
  FIG.hw_696 = function (s) { brg696(s, 0, 0, 0); return { w: 80, max: 5 }; };
  FIG.hw_m5w = function (s) { m5washer(s, 0, 0, 0); return { w: 70, max: 6 }; };
  FIG.hw_nylock = function (s) { s.nut(0, 0, 0, 8, 5, 2.5); return { w: 60, max: 6 }; };
  FIG.hw_shim6 = function (s) { s.cyl(0, 0, 0, 5, 0.3, { cls: 'm', hole: 3 }); s.cyl(-14, 14, 0, 5, 0.3, { cls: 'm', hole: 3 }); return { w: 80, max: 6 }; };
  FIG.hw_panel = function (s) { s.box(0, 0, 0, 100, 139, 3, { cls: 'f' }); return { w: 150 }; };

  /* ---------- printed parts ---------- */
  FIG.pp_pinion = function (s) { s.gear(0, 0, 0, 15, 1, 7, { bore: 2.7 }); return { w: 80, max: 5 }; };
  FIG.pp_stage = function (s) { s.gear(0, 0, 0, 120, 1, 5, { hub: 4.75 }); s.gear(0, 0, 5, 15, 1, 7, { bore: 2.6 }); return { w: 190 }; };
  FIG.pp_final = function (s) { s.gear(0, 0, 0, 120, 1, 5, { hub: 4.75 }); s.gear(0, 0, 5, 24, 2, 7, { hub: 9, bore: 2.6 }); return { w: 190 }; };
  FIG.pp_wheel = function (s) { S4 = [0, 0]; wheel96(s, -21.5); S4 = SH[4]; return { w: 250 }; };
  FIG.pp_pointer = function (s) { dialPointer(s, -31.5, [0, 0]); return { w: 90, max: 4 }; };
  FIG.pp_tower = function (s) {
    s.cyl(0, 0, 0, 11, 10.2); s.cyl(0, 0, 10.2, 20.5, 6.5, { hole: 2.9 });
    for (var i = 0; i < 3; i++) { var a = rad(i * 120); s.hole(8 * Math.cos(a), 8 * Math.sin(a), 16.7, 1.6, 3); }
    s.cyl(70, -70, 0, 22, 4); s.cyl(70, -70, 4, 11, 10); s.hole(70, -70, 14, 8.25, 5);
    s.label([0, 11, 3], 'LOWER', -30, 30, { dot: false });
    s.label([70, -59, 3], 'UPPER', 30, 30, { dot: false });
    return { w: 230, max: 3 };
  };
  FIG.pp_hubs = function (s) {
    s.cyl(0, 0, 0, 22, 7.5); s.cyl(0, 0, 7.5, 11, 4.5, { hole: 2.6 });
    s.cyl(70, -70, 0, 22, 7.5, { hole: 3.3 });
    for (var i = 0; i < 6; i++) { var a = rad(i * 60); s.hole(70 + 18 * Math.cos(a), -70 + 18 * Math.sin(a), 7.5, 1.7, 3); s.hole(18 * Math.cos(a), 18 * Math.sin(a), 7.5, 1.35, 2); }
    s.label([0, 11, 3], 'LOWER', -30, 30, { dot: false });
    s.label([70, -59, 3], 'UPPER', 30, 30, { dot: false });
    return { w: 230, max: 3 };
  };
  FIG.pp_small = function (s) {
    s.cyl(0, 0, 0, 4.5, 9, { hole: 3 });
    s.cyl(-22, 22, 0, 3.6, 1, { hole: 2.6 });
    s.cyl(40, -40, 0, 15, 29.2, { hole: 11.15, depth: 8 });
    s.label([0, 4.5, 0], 'cap', -20, 26, { dot: false });
    s.label([-22, 25.6, 0], 'washer', -10, 26, { dot: false });
    s.label([40, -25, 0], 'bracket', 26, 26, { dot: false });
    return { w: 190, max: 4 };
  };
  // SPACERS_shafts_1-3_696.stl: shaft-2 spacer, shaft-3 spacer, shaft-3 inner spacer, shaft-3 collar
  FIG.pp_spacers = function (s) {
    [[6.5, '6.5', 5], [14, '14.0', 5], [2, '2.0', 4.25], [3.8, '3.8', 4.25]].forEach(function (h, i) {
      s.cyl(-i * 20, i * 20, 0, h[2], h[0], { hole: 3.25 });
      s.label([-i * 20, i * 20 + h[2], 0], h[1], 0, 26, { dot: false, bare: true, size: 13 });
    });
    return { w: 190, max: 4 };
  };
  FIG.pp_stand = function (s) {
    rsqPrism(s, 0, 0, 0, 49.2, 3, 76.2);
    s.poly(rsq(42.8, 0.5).map(function (p) { return [p[0], p[1], 76.2]; }), 'l');
    s.cyl(-110, 110, 0, 39.9, 8.06);
    s.poly(hex2(-110, 110, 11.5).map(function (p) { return [p[0], p[1], 8.06]; }), 'l');
    s.label([0, 24.6, 30], 'tube', 40, 10, { dot: false });
    s.label([-110, 150, 4], 'tripod base\nor the 170 base', 50, 30, { dot: false });
    return { w: 230, max: 2.4 };
  };
  FIG.pp_box = function (s) {
    s.box(0, 0, 0, 110, 165, 37.6);
    s.box(-130, 130, 0, 110, 165, 3.6);
    s.label([55, 165, 20], 'pcb_box', 40, 10, { dot: false });
    s.label([-75, 295, 2], 'pcb_lid + GPS\ncarriers', 40, 20, { dot: false });
    return { w: 230, max: 1 };
  };
  FIG.pp_motor = function (s) { motorBody(s, T, { top: true }); s.cyl(0, 0, 2, 2.5, 20, { cls: 'm' }); return { w: 150, max: 3 }; };

  /* ---------- Z bands: a side elevation of the whole stack ---------- */
  FIG.zbands = function (s) {
    var W = 640, H = 330, z0 = 300, k = 7.2, cw = 118;   // px per mm vertically
    function Y(z) { return z0 - z * k; }
    function R(x, z, w, h, cls) { return '<rect class="' + cls + '" x="' + x + '" y="' + Y(z + h) + '" width="' + w + '" height="' + (h * k) + '"/>'; }
    var col = function (i) { return 40 + i * cw; };
    var svg = '';
    for (var z = 0; z <= 35; z += 5) svg += '<path class="grid" d="M30 ' + Y(z) + 'H' + (W - 12) + '"/><text class="tx dim" x="24" y="' + (Y(z) + 4) + '" font-size="11" text-anchor="end">' + z + '</text>';
    svg += '<rect class="f" x="30" y="' + Y(0) + '" width="' + (W - 42) + '" height="' + (T * k) + '"/>';
    svg += '<text class="tx" x="' + (W - 18) + '" y="' + (Y(0) + 20) + '" font-size="11" text-anchor="end">baseplate 4.3</text>';
    var st = [
      { i: 0, name: 'S0 motor', w: null, p: [2, 7, '15T'] },
      { i: 1, name: 'S1', w: [2, 5, '120T'], p: [7, 7, '15T'] },
      { i: 2, name: 'S2', w: [8.5, 5, '120T'], p: [13.5, 7, '15T'] },
      { i: 3, name: 'S3', w: [15, 5, '120T'], p: [20, 7, '24T m2'] },
      { i: 4, name: 'S4 output', w: [21.5, 5, '96T m2'], p: null, b: [26.5, 3, 'body to 29.5'] }
    ];
    st.forEach(function (c) {
      var x = col(c.i), ax = x + 44, wb = WB[c.i];
      svg += '<path class="ax" d="M' + ax + ' ' + Y(-1) + 'V' + Y(36) + '"/>';
      if (wb) {
        svg += R(ax - 18, 0, 36, 1, 'm');                                     // M5 washer
        if (wb.sp) svg += R(ax - 18, 1, 36, wb.sp, 'sp');                     // printed spacer
      }
      if (c.w) svg += '<rect class="f" x="' + (x - 10) + '" y="' + Y(c.w[0] + c.w[1]) + '" width="62" height="' + (c.w[1] * k) + '"/><text class="tx" x="' + (x + 12) + '" y="' + (Y(c.w[0] + c.w[1] / 2) + 4) + '" font-size="11" text-anchor="middle">' + c.w[2] + '</text>';
      if (c.b) svg += '<rect class="f" x="' + (x - 10) + '" y="' + Y(c.b[0] + c.b[1]) + '" width="62" height="' + (c.b[1] * k) + '"/><text class="tx" x="' + (x + 60) + '" y="' + (Y(c.b[0] + c.b[1] / 2) + 4) + '" font-size="10">' + c.b[2] + '</text>';
      if (c.p) svg += '<rect class="f" x="' + (x + 52) + '" y="' + Y(c.p[0] + c.p[1]) + '" width="' + (c.p[2].indexOf('24') === 0 ? 52 : 40) + '" height="' + (c.p[1] * k) + '"/><text class="tx" x="' + (x + 52 + (c.p[2].indexOf('24') === 0 ? 26 : 20)) + '" y="' + (Y(c.p[0] + c.p[1] / 2) + 4) + '" font-size="11" text-anchor="middle">' + c.p[2] + '</text>';
      if (wb) {
        wb.brg.forEach(function (bz) { svg += '<rect class="dl" x="' + (ax - 15) + '" y="' + Y(bz + 5) + '" width="30" height="' + (5 * k) + '" fill="none"/>'; });
        wb.stack.forEach(function (p) { svg += R(ax - 10, p[0], 20, p[1], p[2]); });
        svg += R(ax - 20, headZ(c.i), 40, 4.5, 'm');                          // the bolt head
      }
      svg += '<text class="tx cnt" x="' + ax + '" y="' + (z0 + 38) + '" font-size="13" text-anchor="middle">' + c.name + '</text>';
    });
    svg += '<path class="warnln" d="M30 ' + Y(21.5) + 'H' + (col(2)) + '"/><text class="tx" x="' + (col(0) + 2) + '" y="' + (Y(21.5) - 5) + '" font-size="11">96T underside 21.5: the S1 head tops out at 19.5</text>';
    svg += '<text class="tx" x="' + (W - 18) + '" y="' + (Y(35) + 4) + '" font-size="11" text-anchor="end">dashed: 696ZZ inside the gear</text>';
    return flat(s, W, H + 50, svg);
  };
  window.MECH = { plate: plate, machine: machine, hcyl: hcyl, flat: flat };
})();
