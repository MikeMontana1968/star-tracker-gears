import csv, sys, datetime as dt
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt, matplotlib.dates as md
src, out = sys.argv[1], sys.argv[2]
t, v, st, cam = [], [], [], []
for r in csv.DictReader(open(src)):
    t.append(dt.datetime.strptime(r["local_time"], "%Y-%m-%d %H:%M:%S"))
    v.append(float(r["battery_v"])); st.append(r["state"]); cam.append(r["cam_recording"] == "True")
D = lambda s: dt.datetime.strptime(s, "%Y-%m-%d %H:%M:%S")
ink, ink2, grid, blue, band = "#191919", "#666666", "#e6e6e6", "#257de0", "#f2f2f2"
plt.rcParams.update({"font.family": "Segoe UI", "font.size": 9})
fig, ax = plt.subplots(figsize=(10, 4.6), dpi=150)
ax.axvspan(D("2026-12-10 22:00:00"), D("2026-12-11 06:38:43"), color=band, zorder=0)
ax.plot(t, v, color="#a8c8f0", lw=1, zorder=2)
import statistics as stt
sm=[stt.median(v[max(0,i-7):i+8]) for i in range(len(v))]
ax.plot(t, sm, color=blue, lw=2, zorder=3)
lo = min(v); tl = t[v.index(lo)]
ax.plot([t[0]], [v[0]], "o", ms=6, color=blue, mec="white", mew=1.5, zorder=4)
ax.annotate(f"{v[0]:.2f} V", (t[0], v[0]), xytext=(6, 6), textcoords="offset points", color=ink)
ax.plot([tl], [lo], "o", ms=6, color=blue, mec="white", mew=1.5, zorder=4)
ax.annotate(f"lowest logged {lo:.2f} V ({tl:%H:%M})", (tl, lo), xytext=(-8, -16), textcoords="offset points", ha="right", color=ink)
ax.plot([t[-1]], [v[-1]], "o", ms=6, color=blue, mec="white", mew=1.5, zorder=4)
ax.annotate(f"{v[-1]:.2f} V idle", (t[-1], v[-1]), xytext=(0, -18), textcoords="offset points", ha="right", color=ink)
ymax = max(v) + 0.12
for when, lab in [("2026-12-10 21:50:22", "camera\nrecording"), ("2026-12-10 22:00:00", "tracking\nstarts"),
                  ("2026-12-11 01:02:04", "divergence\nwarning 0.5°"), ("2026-12-11 06:38:43", "sunrise stop,\ncamera off"),
                  ("2026-12-11 06:49:05", "rewound,\nparked")]:
    x = D(when); ax.axvline(x, color=ink2, lw=0.8, ls=(0, (3, 3)), zorder=1)
    ha = "right" if "parked" not in lab and "sunrise" in lab else ("left")
    ax.text(x, ymax, lab, ha="right" if "sunrise" in lab or "camera\n" in lab else "left", va="top", fontsize=8, color=ink2,
            transform=ax.transData, bbox=dict(fc="white", ec="none", pad=1))
ax.set_ylim(min(v) - 0.12, ymax + 0.02)
ax.set_ylabel("Battery (V)", color=ink2)
ax.xaxis.set_major_formatter(md.DateFormatter("%H:%M")); ax.xaxis.set_major_locator(md.HourLocator())
ax.grid(axis="y", color=grid, lw=0.8); ax.set_axisbelow(True)
for s in ("top", "right"): ax.spines[s].set_visible(False)
for s in ("left", "bottom"): ax.spines[s].set_color("#bbbbbb")
ax.tick_params(colors=ink2)
fig.suptitle("12 V jump box voltage, night of Dec 10–11, 2026 (tracker + HERO6 on one battery)", x=0.01, ha="left", fontsize=11, color=ink)
ax.set_title("Readings once a minute from the tracker's battery sense. Light line = each reading, dark line = 15-min median. Grey band = tracking. Device-recorded minimum 12.27 V (between samples).",
             loc="left", fontsize=8, color=ink2)
fig.tight_layout(); fig.savefig(out, facecolor="white")
print(len(v), v[0], lo, tl, v[-1])
