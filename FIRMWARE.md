# Firmware — implementation plan and status

Companion to **[HARDWARE.md](HARDWARE.md)**. This file is the resumable one: it
carries the architecture, the decisions already made, the pin map as built, and
the slice-by-slice build order. **HARDWARE.md §5 is superseded by §4 here** —
that table predates the OLED board and the DS3231 interrupt line.

**Status (2026-11-22): slices 0-6 built; the night FSM, web UI and GoPro driver run on the board**
(see "Slice 6 as built"). The GoPro driver still has to meet a real HERO6. The
PlatformIO project is `firmware/` (`platformio.ini`, `src/main.cpp`,
`include/config.h`, `lib/motion/`, `test/test_motion/`); the other folders
under `firmware/` are arduino-cli bench sketches.

---

## 0. Where this stands

| Slice | What | Blocked on | State |
|---|---|---|---|
| 0 | Board bring-up: verify the actual pinout, PlatformIO env | — | **done** 2026-11-21 |
| 1 | `motion/` — step engine, position counter, both rate profiles | slice 0 | **done** 2026-11-21 (see below) |
| 2 | `app/fsm` + fake camera + host-side simulator | — | **done** 2026-11-22; runs on the board (see "The FSM on the board") |
| 3 | `hal/` — DS3231, AS5600, TMC2209 UART, battery, OLED, deep sleep | modules on hand | **done** 2026-11-22; encoder map calibrated |
| 4 | Schedule parse/validate + solar solver (host-tested) | — | **done** 2026-11-22; LittleFS storage on the board |
| 5 | Web server, status JSON, static UI, config AP | slice 2 | **done** 2026-11-22 (see "Slice 5 as built"); phone check over Wi-Fi pending |
| 6 | Real GoPro driver + `discover`; answers the 3 hardware unknowns | HERO6 | **built** 2026-11-22, host-tested; needs the HERO6 for the hardware checks (see "Slice 6 as built") |

Slices 2 and 4 need no hardware at all and are unit-testable on the laptop.
Start slice 0 and slice 2 in parallel if you want to move fast.

### Slice 1 as built

- `StepEngine` (pure C++, host-tested: `pio test -e native`, 11 cases) holds
  the canonical 1/32 position counter, the exact sidereal target
  (`q*U + r*U/S`, no overflow), a trapezoid slew, `moveToForward` with the
  backlash overshoot, and the travel envelope. Tracking refuses to start
  until a forward arrival has taken the lash up; the bench `t` command does
  that pre-roll itself. Catch-up after a stall is capped at 1600 pulses/s.
- `StepTimer`: 20 kHz hardware-timer ISR on core 1, one spinlock
  (`MotionLock`) for commands. Builds on Arduino-ESP32 2.x and 3.x.
- Still standalone 1/8 (MS1/MS2 at GND): one pulse = 4 units. MRES 1/32 for
  tracking waits for the TMC2209 UART driver in slice 3.
- **Bench results:** 30x tracking ran at 0.1254 deg/s (0.1253 predicted),
  position within one pulse of target throughout. A 25.3 deg rewind and the
  return forward (~500k pulses) came back to the same encoder count +-1:
  **no lost steps at 3200 pulses/s.** A full 180 deg rewind at that rate is
  ~9.7 min.
- **The AS5600 is non-linear by ~3% locally** (enc-pos grew to 84 arcmin over
  a 25 deg sweep, repeatably). That is magnet eccentricity, not slip. The step
  counter is the position; the encoder seeds it at boot (+-~1.5 deg) and
  answers "is it turning?". A raw-vs-position map from one full sweep would
  tighten the seed -- slice 3.

### Slice 3 as built (2026-11-22)

`lib/hal/`: `Tmc2209`, `As5600`, `Ds3231`, `Board` (load switches, VBAT,
LED, wake, deep sleep), `Oled`, plus two pure, host-tested pieces:
`CivilTime` (UTC calendar, Hinnant) and `EncoderMap`. Host tests: 16 cases
across `test_motion` and `test_hal`.

| Part | Bench result |
|---|---|
| TMC2209 UART | answers at address 0 with JP3 fitted. GCONF 0x1C1 (UART owns PDN, MRES from register, VREF still scales current), IRUN 31 / IHOLD 16. **1/8 for slews, 1/32 for tracking**, switched while idle and verified by CHOPCONF read-back. 10x tracking at 1/32: on target, enc-pos within 4'. |
| Driver watchdog | GSTAT.reset polled at 1 Hz and **confirmed against GCONF** (a real reset returns it to 0x101 and IFCNT to 0) before acting: re-apply config, stop motion, re-seed from the encoder. Caught several real resets -- see the supply note. |
| AS5600 | raw / AGC 46 / magnitude 2100 / magnet flags. |
| DS3231 | set from the PC (`T <unix>`), UTC; temperature; OSF; alarm 1 pulls WAKE low on time. |
| Deep sleep | `S 12`: slept, RTC alarm woke it 12 s later, wake cause reported as alarm, flag cleared. TMC EN held high through sleep (RTC GPIO hold). |
| Battery | 12.3 V on the bench supply (R14/R15 = 118/18). |
| OLED | 8-line status page at 2 Hz -- not yet eyeballed. |

> **Bench supply current limit: 500 mA minimum.** At 0.4 A (and at 0.03 A)
> the start of every move pulled VM below the TMC2209's ~5.5 V reset: the
> UART went silent for 5-22 s and the chip came back at its defaults (MRES
> 1/8, so any pulses counted at 1/32 were wrong). At 500 mA a minute of
> 10x tracking ran with no resets. The driver limits the coil current
> itself; the supply limit only has to pass the move-start surge.

**Encoder map (2026-11-22):** `c` swept -1.5..181.5 deg forward in 1 deg
steps (184 points, ~11 min, NVS). 2049 counts over 183 deg = 11.20/deg vs
11.38 ideal: the eccentricity is ~1.6% over this half-turn. Checked after a
full rewind at 0, 0.75, 45.5, 90.25, 135.75, 179 deg: encoder (via the map)
within **-12 .. +10 arcmin** of the step counter (the straight line was off
by 84' over 25 deg). Two full round trips, no lost steps.

**Jam + slip guards** (added after the first sweep ground against over-tight
nuts and teeth skipped 25.8 deg unseen): any move stops if the encoder moves
< 3 counts per 1 deg commanded (jam), or if encoder-minus-position drifts
> 2 deg (map) / 4 deg (line) within one move (slip). Both fired correctly
on real binds before the gear train got spacers, wide washers and jam nuts.
The gear wobble behind those binds: stage gears on #12 screws (~5.5 mm) in
6.0 mm printed bores -- a 5.7 mm bore or bushings is the proper fix.

OLED status page confirmed. Load switches metered: camera J3 5.0 V on, off
on command (with no load C7 bleeds slowly through LED2 below ~1.8 V --
normal); GPS J9.2 4.95 V unloaded, **4.79 V with the NEO-6M attached**, 0 V
at boot. (A first reading of 2.96 V was a GPS wiring fault, since fixed.)
**Slice 3 complete.**

### Slice 2 as built (2026-11-22)

`lib/app/Platform.h` -- the FSM's whole world as small interfaces (clock,
motion, sensors, GPS, camera, store, schedule, system). Nothing blocks:
camera and GPS steps are started and polled, every wait is a deadline the
FSM checks itself. `lib/app/Fsm` -- the s3 state machine, pure C++, plus a
WAIT_START state (oriented and recording before the start time). Tracking
uses the night's own origin (`startTrackingAt`: start angle at start time),
so a late start or a resume lands on the sky, not where the shaft happens
to be.

**Deep sleep is a reboot, in the simulator too.** `test/test_fsm_sim/Sim.h`
fakes every interface over a simulated clock and destroys/rebuilds the FSM
from the persisted record at every wake, so each simulated night exercises
the resume path. The model keeps the step counter and the true shaft angle
separate, so a jam is a real divergence.

18 scenarios, ~2.7 s: a good night (asleep until start - 10 min, on the
sidereal line mid-night, parked, camera and GPS off after); three nights in
a row; camera failing at wake / config / start / hanging -> night still
completes (D2); camera `required` + failure -> skipped, parked; camera
`none` never touched; brownout mid-track -> resumes on the sky, camera state
and the night's start time kept; brownout mid-rewind -> finishes it;
envelope violation -> refused without moving; battery low -> SAFE_STOP, camera
stopped then unpowered, rewound; jam -> FAULT at 2.0-2.2 deg, no blind
rewind, button-only wake, later nights not attempted; button wake from fault
-> CONFIG_AP -> back to FAULT; no GPS fix -> RTC kept, tracks; GPS corrects a
7 s RTC error and reports it; RTC lost power + no GPS -> skipped; power-on 3 h
late -> starts on the sky; a night across the year end; dead encoder at boot
-> FAULT; position moved while asleep -> logged. Mutation-checked: breaking
the camera policy or the divergence threshold fails the matching test.

Not yet: an ESP32 `Platform` over lib/motion + lib/hal (the bench console
is still `main.cpp`), the real schedule (slice 4), CONFIG_AP's radio and the
API (slice 5), the GoPro driver (slice 6).

### Slice 4 as built (2026-11-22)

- `lib/app/Solar` -- NOAA solar position, iterated at the event. Against
  **Skyfield 1.54 / JPL DE421** (84 crossings: sunset, civil, nautical,
  astronomical, evening and morning, solstices and equinox, at 34.6 N, Greenwich,
  Sydney, Tromso, the equator): **worst mid-latitude error 2 s**; all 12
  no-crossing cases (Greenwich June astronomical, Tromso midnight sun and polar
  night) correctly report none. Regenerate the table with
  `firmware/tools/twilight_ref.py <de421.bsp>`.
- `lib/app/Schedule` -- the s5 JSON (format in the header), ArduinoJson 7.
  Four validation layers, every error collected with a path
  (`defaults.stop.event: unknown event 'dusk_astro'`); warnings (a listed night
  with no darkness, a twilight fallback) do not fail the upload. The defaults'
  envelope and 16 h checks scan the next 366 nights. Fallback astronomical ->
  nautical -> civil -> skip, with `NightPlan.fallback` recording the levels.
  "date" is the local date of the evening; `repeat_after_list` schedules every
  date after the last listed one (gaps between listed dates stay unscheduled).
- GPS: after a fix the FSM calls `setSite` + `refresh`, so tonight's times
  follow the tracker (2 deg east = 8 min earlier, tested).
- Two consequences worth knowing: the s5 example's `start_angle_deg: -90` is
  refused by the current -2..182 envelope (angles here are from the start
  position, 0 = parked); and `repeat_after_list` is refused at high latitude
  where winter nights exceed 16 h or 182 deg (Tromso: ~19 h).
- Tests: `test_schedule` (9) and two FSM scenarios driving the real schedule
  (three dusk-to-dawn nights with a skip; GPS moving the times). 46 host tests.
- Not yet: LittleFS storage (atomic write, `schedule.good.json` fallback) and
  the upload endpoint -- both land with the ESP32 Platform / slice 5.

### The FSM on the board (2026-11-22)

`src/EspPlatform.{h,cpp}` implements every `app::Platform` interface over
lib/motion + lib/hal; `src/main.cpp` boots the FSM. Builds:
`pio run -e esp32-oled` (the tracker) and `pio run -e esp32-bench` (the
slice 1/3 bench console, `src/bench_main.cpp`, unchanged).

- **Clock** DS3231 read every 10 s, carried on `millis()` between (ms resolution
  for the tracking origin). **Motion** 1/8 slews, 1/32 tracking, jam + slip
  guards and the driver-reset watchdog in `service()` -- a guard stop shows the
  FSM a move that ended short, so ORIENT/REWIND fault and TRACK safe-stops.
  The engine's timebase is `esp_timer + 1e13 us` (`engineNowUs()`), because
  esp_timer restarts at 0 every boot and a resumed night's origin is hours
  before it. **GPS** `lib/hal/Nmea.h` (RMC + GGA, checksums, host-tested) on
  UART1 18/5 at 9600; a fix needs RMC 'A', GGA quality >= 1, >= 4 sats, HDOP
  <= 5, and only sentences since this power-on count. **Camera** no driver
  until slice 6: every step fails at once, so best_effort nights track.
  **Store** Persist in NVS (written only when it changes); night reports as
  NDJSON in LittleFS `/nights.ndjson` (rotated at 32 KB). **Schedule**
  LittleFS `/schedule.json`, validated at every boot, `/schedule.good.json`
  promoted after each completed night and used if the live one is rejected;
  uploads validate first, then write tmp -> rename.
- **Stay-awake** (NVS, **default ON for the bench**): `sleepUntil` holds in
  place on USB and restarts at the wake time (or on WAKE low) instead of deep
  sleeping; the next boot cannot tell the difference. **Turn it off with `B`
  before deployment** -- the OLED shows `STAY-AWAKE (bench)` while it is on.
- Console: `s n U<json> T<unix> r[n] g B F Z` (see main.cpp).
- The loop task runs with a 16 KB stack (`SET_LOOP_TASK_STACK_SIZE`), and the
  1.5 KB validation message lists are static: the first hardware upload
  overflowed the default 8 KB.
- **Hardware night, 2026-11-22 05:35-05:45Z** (fixed-UTC test night, camera and
  GPS policy none): IDLE -> PREFLIGHT -> ORIENT -> WAIT_START -> TRACK at 1/32
  from 05:35:00 exactly -> stop at 05:45:00 at 2.512 deg (2.51 planned) ->
  REWIND (11 s) -> report -> IDLE, re-armed 6 h ahead. Max encoder divergence
  0.216 deg (lash + map), min battery 12.15 V.

### Slice 5 as built (2026-11-22)

- **Radio is a state attribute** (s3). `Fsm::radioFor()` is the one table and
  `enter()` the one caller of `ISystem::radio()`: CONFIG_AP -> AP; a bench
  test track -> AP for the whole run; WAIT_START/TRACK -> AP when
  `ap_during_track` (D8, default on); CAM_* and a CAM_STOP/SAFE_STOP with a
  running camera -> STA (slice 6; until then STA leaves the radio off);
  everything else, and sleep, off. Never AP and STA together.
- **CONFIG_AP**: every API request counts as activity, so a polling page keeps
  it up; 10 min of silence -> HOME -> IDLE. **A scheduled night still wins**:
  when tonight's wake time arrives CONFIG_AP hands over to HOME even with a
  phone attached. The button mid-night resumes the night instead of opening
  config.
- **`Fsm::command()`** -- `halt` (anywhere: motor stops now, night written up as
  stopped, CONFIG_AP), `end_night` (a night in progress: SAFE_STOP -> rewind),
  and in CONFIG_AP only: `goto`/`jog` (inside the envelope), `home`,
  `clear_fault`, `test_track` (N min from park, camera + GPS policy none, AP up,
  back to CONFIG_AP after; never consumes a real night), `sleep_now`. Anything
  else is refused with a reason; the API returns it as **409**.
- **`lib/net/Api`** is the s7 API as a pure function of a request (routing,
  JSON, command mapping) over a `net::Host` the device implements; host-tested
  against the simulator (`test_net`, 9 cases). `LogRing` keeps the last 64 log
  lines with sequence numbers for `/api/log?since=N` (lines lost while a client
  was away are counted, not skipped).
- **`src/Net.cpp`**: softAP `StarTracker-XXXX` (WPA2, `AP_PASS` in config.h --
  **the repo is public: change it before the tracker goes outdoors**), channel
  6, 192.168.4.1, captive-portal DNS so a phone opens the page itself, the
  synchronous WebServer in `loop()` (a slow request can delay the FSM tick,
  never a step). `EspHost` fills the hardware half of the status struct,
  including AS5600 AGC/magnitude/magnet and the servo error.
- **The UI** is `firmware/web/index.html`: one static page, vanilla JS, 1 Hz
  polling, dark and red-light themes, controls enabled by state. It is gzipped
  into the firmware at build time (`tools/embed_ui.py`, ~8 KB) rather than put
  on LittleFS, because `uploadfs` would erase the schedule and night log.
  Open `web/index.html?mock` in any browser to work on it with no board.
- Console: `A` restarts as if the button was pressed (CONFIG_AP); `H <METHOD>
  <path> [body]` runs one request through the same Api -- every endpoint was
  exercised on the board this way.
- **Hardware, 2026-11-22**: AP up as `StarTracker-2E74`; goto/jog/home,
  409 refusals, log, night list, schedule all answered; a 2-minute test track
  over the API ran PREFLIGHT -> ORIENT -> TRACK -> park -> report (`"test":true`)
  -> back to CONFIG_AP with the AP still up. Flash is now 79% of the 1.25 MB app
  partition; slice 6's HTTP client should fit, but a bigger app partition
  would mean repartitioning (which wipes LittleFS).
- **Lash seen on the way**: after a boot that seeds the counter from the
  encoder with the train relaxed, the first reversal showed a standing ~0.5
  deg encoder-vs-counter offset; re-seeded forward-loaded, forward moves land
  within one encoder count and `home` ends 0.06-0.17 deg short (lash left
  after the 0.44 deg overshoot). `repeat_test` should settle `BACKLASH_UNITS`.
  The "position moved while asleep" warning (threshold 0.5) can fire on that
  relaxed-train offset alone.
- Not yet: `discover`, `/api/camera/dump`, the GoPro STA (slice 6).

### Diagnostics, calibration and the Schedule Studio (2026-11-22)

- **Diagnostics** (`Fsm::diag`, CONFIG_AP only, HALT aborts): waypoints
  base -> (base + out -> base) x N, the encoder read 400 ms after each arrival.
  The reference is taken after a pure forward approach (prime 1 deg below
  base), so the encoder's absolute offset drops out. Kinds: wiggle (+-2 deg
  here), sweep (park -> N deg -> park), repeat (= s3's `repeat_test`: return
  error in arcsec, mean / sigma / max). Per-run overrides of the overshoot
  (`overshoot_deg`, 0 = return error is the lash) and slew (`slew_hz`), always
  restored. `coils` on/off. Every guard trip prints its numbers to serial;
  `/api/status` carries the TMC2209 DRV_STATUS flags.
- **Calibration:** `firmware/tools/Run-Calibration.ps1` runs a fixed suite over
  the serial `H` API (park lash, lash vs angle, slew speed vs lost steps, a
  180 deg sweep). Baseline of the screw-post train:
  `docs/calibration/2026-11-22_baseline_screw_posts.md` -- lash < 0.09 deg at
  park, ~0.75 deg at 47-48.5 deg; 3200/s rewinds lose steps, 2000/s does not, so
  `SLEW_MAX_HZ` = 2000 and the orient/rewind/home deadlines are 20 min.
  `BACKLASH_UNITS` (0.44 deg) is ample at park, short at 47 deg.
- **Schedule Studio:** `firmware/tools/Start-ScheduleStudio.cmd` starts
  `tools/usb_bridge.py` (pyserial), which serves `web/studio.html` and the phone
  UI on http://localhost:8780 and forwards every `/api` call over USB as one
  `H` console line. New endpoints: `POST /api/schedule/check` (validate only,
  plus the nights it resolves, skips with reasons), `GET /api/schedule/nights`,
  `DELETE /api/schedule`. The FSM now holds a forwarding schedule, so an upload
  or delete takes effect without a restart.

### Slice 6 as built (2026-11-22) -- the GoPro HERO6

- **`lib/cam/CamProfile`**: `/camera_profile.json` (D6: data, not code) --
  Wi-Fi ssid/password, MAC (for WoL), the mode/shutter/sleep command paths,
  `verify_mode` (status keys that must read the NightLapse mode back), the
  settings to apply, which status keys mean recording / battery % / SD KB,
  sleep-after-stop and timing. Validated with paths like the schedule.
  `firmware/web/camera_profile.example.json` carries the community HERO5/6
  values, **unverified on this camera**.
- **`lib/cam/GoPro`**: the sequences over a small `Io` (host-tested against a
  simulated HERO6, `test_cam`, 10 cases): `wake` (join -> already awake? ->
  WoL x3 to 10.5.5.9 and .255 port 9 -> rail cycle on GPIO 32 and once more,
  inside `wake_s`), `configure` (mode, every setting, then **read the status
  back** and fail naming the setting that differs, or an SD under 50 MB),
  `start`/`stop` (until the recording key reads 1/0; stop first **rejoins**
  the AP, then sleeps the camera), `discover` (info, status and the whole
  `/gp/gpControl` tree to LittleFS). Every loop checks cancel and its deadline.
- **`src/EspCamera`**: the sequences run in a FreeRTOS task on **core 0**
  (HTTPClient and the WiFi join block; the FSM only begin()s and poll()s).
  The radio's STA mode joins the profile's ssid (`web::setStaCredentials`).
  No profile -> every step fails at once and best_effort nights track.
- **FSM**: `Cmd::Discover` (CONFIG_AP: radio STA, camera on, dump, back to AP;
  cut off at `cam_total_ms`; HALT cancels it) and `Cmd::TestTrackCamera` (a
  test track that runs the whole camera path, best effort). Host tests: 74 + 11.
- **API**: `GET/PUT/DELETE /api/camera/profile` (GET masks the password; a
  masked password on PUT keeps the stored one), `GET /api/camera/dump`
  (files + model/firmware), raw files at `/camera/{info,status,dump}.json`
  (Wi-Fi: streamed by WebServer; USB: the bridge uses the console `K <file>`
  command). `camera` block in `/api/status`.
- **UI**: phone page Camera card (status, Discover, Test track + camera);
  Schedule Studio Camera profile card (ssid / password / MAC form -- the
  password is typed by the user and never shown back -- profile JSON, and the
  camera's own settings tree from the dump: click a value to put it in the
  profile).
- **On the board without a camera** (2026-11-22): a dummy profile -> discover
  failed in ~30 s with "could not join the camera AP", radio back to AP,
  rail off. Flash 84% of the app partition.
- **Still to do with the HERO6 in hand** (the three unknowns, s9): discover
  dump -> verify every profile id/value; does WoL wake it from sleep; does
  its AP stay rejoinable mid-record (`test_track` + camera answers this);
  standby draw on the rail.

`firmware/sidereal_drive/sidereal_drive.ino` stays where it is as the reference
artefact. Its accumulator migrates into `lib/motion/`; the sketch is not the
build target.

---

## 1. Decisions taken (and why) — 2026-09-17

| # | Decision | Rationale |
|---|---|---|
| D1 | **Position-servo step engine, not deadline-based** | Jitter is free, lost steps are not. Servoing to a computed position makes the drive immune to WiFi stalls and gives free mid-night resume. §2 |
| D2 | **Tracking is the mission; the camera is best-effort** | Bench repeatability runs need tracking with no camera at all, and other camera bodies are coming. Camera failure logs and continues. §3 |
| D3 | **Rewind for v1**, forward-only noted as the better end state | Forward-only removes every direction reversal but needs the slip ring. A slack cable loop is the v1 reality and the cable must not bind. |
| D4 | **DS3231 INT on GPIO 33**, wired-OR with the config button | Was missing from the pin map entirely. Deep sleep cannot be woken by an alarm that is not connected to anything. §4 |
| D5 | **On-device solar computation**, with absolute-UTC override | Makes the 3-day schedule an override on indefinite operation, which is what justifies the solar panel. §5 |
| D6 | **Camera setting IDs live in a data file**, never in code | The HERO6 gpControl tree is unmeasured. A `discover` command dumps it; firmware reads a profile. Unblocks all firmware work now. §6 |
| D7 | **Status by 1 Hz polling of one JSON struct** | A dropped SSE stream looks identical to "nothing is happening" — the worst failure mode to make invisible on an unattended device. §7 |
| D8 | **AP up during TRACK**, config flag, default on while debugging | ~100 mW, ~1.2 Wh of a 43 Wh night. The GoPro does not need the radio once the shutter is running. |
| D9 | **PlatformIO, not the Arduino IDE** | Host-side unit tests (`platform = native`) are the only way to validate a 3-night schedule without waiting 3 nights. §8 |

| D10 | **GPS is the time and position authority; the DS3231 stays** | A GPS cannot wake a sleeping ESP32 at a time, needs sky view and ~45 mA just to know the time, and has nothing to say under cloud. The RTC is the bootstrap; the GPS disciplines it. §5 |

### GPS — now in v1 (was deferred)

A GPS module solves time authority and site coordinates in one part, and a
magnetometer helps the polar alignment that the README says dominates everything.

Module: **GY-NEO6MV2** (u-blox NEO-6M). PPS on **GPIO 23**, UART on
**GPIO 5 / 18** (nets named by direction), power switch on **GPIO 17**. A compass (QMC5883L `0x0D` or
HMC5883L `0x1E`) still drops onto the existing I²C bus, and stays v2.

> ### Wiring note: the GY-NEO6MV2 does not break out PPS
>
> Its header is four pins, `VCC RX TX GND`. The NEO-6M's TIMEPULSE output
> drives the on-board PPS **LED** rather than a pin. J9 on the controller
> board is laid out so the module's 4-wire cable plugs into pins 2–5 and
> **PPS is a fifth pin you solder a flying lead to**, tapped at that LED.
> Check your own board first — some revisions do bring a PPS pad out.
>
> Be honest about what PPS buys here. It sets the RTC to sub-second accuracy
> and it *measures* the crystal's true ppm error. It does **not** meaningfully
> improve tracking: 20 ppm over a 12 h night is 3.6 arcsec at the output, and
> polar alignment error is three orders of magnitude larger. PPS is an
> instrument here, not a control input, and it must never correct step
> *phase* mid-track — see the rule in §5.

---

## 2. Motion: one ISR, one position counter, two rate profiles

Four layers. The boundary that matters is between the top two:

```
  app/     state machine, schedule, policy          core 0, soft realtime
  net/     web server, GoPro client, WiFi mode      core 0, blocking allowed
  ----------------------------------------------------------------
  motion/  position counter, rate profiles, ISR     core 1, hard realtime
  hal/     TMC2209, AS5600, DS3231, OLED, ADC       either
```

**The step generator must be unable to lose a step no matter what the WiFi stack
does.** `WiFi.begin()`, DNS and `HTTPClient` block for tens to hundreds of ms
inside the Arduino stack. At 152 steps/s a 200 ms stall is 30 dropped steps —
3 arcsec of permanent output error that nothing downstream can detect.

### The inversion

Do not ask "is a step due?". Ask "where should I be?":

```
target_usteps(t) = (elapsed_us * USTEPS_PER_REV) / SIDEREAL_US   // 64-bit, exact
while (pos_usteps < target_usteps) emit_one_step();
```

Same Bresenham arithmetic as the existing sketch, different subject. Block it for
200 ms and it emits 30 pulses back to back and is exactly where it should be.

Consequences worth naming:

- **Self-healing against any core-0 stall.** No critical sections around WiFi.
- **Tracking and slew become one mechanism** with two `target()` functions. One
  position counter, one place that touches DIR, no handoff seam.
- **Mid-night resume is free.** Reboot at 02:00, read the encoder, recompute
  `target` from `now - start_time`, catch up in one slew. You lose frames, not
  the night. This is impossible with a deadline-based stepper.

Implementation: a GPTimer ISR at a fixed **20 kHz tick pinned to core 1**,
emitting at most N pulses per tick. 50 µs of jitter, which is 0.0008 arcsec of
sidereal motion. Irrelevant.

### Two rate profiles

| | Tracking | Slew (orient / rewind) |
|---|---|---|
| Rate | 152.13 usteps/s | ~6.7 kHz pulses |
| MRES | 1/32 | **1/8** (set over UART) |
| Target fn | Bresenham vs. sidereal clock | trapezoid ramp to a position |
| Duration | 12 h | ~4.1 min for 180.5° |

180.5° of output is 1024 motor revolutions. At 1/32 that is 6.55 M pulses and
would need 27 kHz. At 1/8 it is 1.64 M pulses at 6.7 kHz — and the TMC2209's
MicroPlyer interpolates to 1/256 internally regardless, so nothing is lost.

> **Trap: `pos_usteps` must stay in one canonical unit.** Keep it in 1/32 units
> always; a 1/8 pulse advances it by 4. Do not let the counter's meaning change
> with MRES. That works on the bench and loses a revolution at 3 a.m.

### Backlash discipline lives in exactly one function

```
moveToForward(int64_t target_usteps)   // the ONLY thing that writes DIR
```

If the move would arrive travelling in reverse, overshoot past the target by
`BACKLASH_USTEPS` and come back forward. Nothing else may set direction.

| Quantity | Value |
|---|---|
| Output backlash (final mesh, 0.35 mm / 96 mm) | 3.6 mrad ≈ **750 arcsec** = 0.208° |
| usteps per output degree | 36,409 |
| `BACKLASH_USTEPS` | ~7,600 → **use 10,000** for margin |
| Overshoot cost at slew | 2,500 pulses ≈ 0.37 s |

750 arcsec is the largest correctable error in the machine and it is entirely a
software discipline problem. With D3 (rewind), every single night crosses it.

### Travel envelope is a hard limit, enforced in firmware

12 h of tracking is **180.5°** of output rotation. With a slack cable loop rather
than a slip ring, the cable sets a physical arc. The firmware must refuse a
schedule that would run past it rather than discover it at 4 a.m. by pulling the
USB-C out of the camera.

`TRAVEL_MIN_DEG` / `TRAVEL_MAX_DEG` are **compile-time constants**, not schedule
fields. A phone must not be able to widen them. Measure the real arc once the
cable is routed and set them then.

> **Encoder wrap:** the AS5600 is 12-bit over one revolution and the output turns
> <1 rev per night. Orient the magnet so the 180.5° working arc does not cross
> the 0/4095 boundary — put the start near raw 90° so the sweep ends near 271°.
> Then no wrap handling is needed anywhere.

---

## 3. State machine

The camera path is a **best-effort side branch**, not a gate (D2).

```
                        +--------------------------------------+
  power on              |                                      |
    |                   |                                      |
    v                   |                                      |
  BOOT --> HOME --> IDLE (deep sleep; GPIO33 wake armed)        |
           |         |  ^                        radio: OFF    |
    encoder bad      |  +---------- button --> CONFIG_AP -------+
           |         |                         radio: AP
           v         |  RTC alarm, start - lead               timeout 10 min
         FAULT       v
           ^     PREFLIGHT   battery, encoder, schedule, envelope check
           |         |       radio: OFF            deadline 10 s
           |         v
           |     TIME_SYNC   GPS on, wait for fix, set DS3231, GPS off
           |         |       radio: OFF            deadline 120 s
           |         |       no fix -> log it, keep the RTC, carry on
           |         v
           |      ORIENT     moveToForward(start_angle)
           |         |       radio: OFF            deadline 6 min
           |         v
           |    +- CAM_SEQUENCE ------------------------------+
           |    |  CAM_POWER -> CAM_WAKE -> CAM_CONFIG -> START|
           |    |  radio: STA(gopro)      deadline 150 s total |
           |    |                                              |
           |    |  any failure, or camera_policy == none:      |
           |    |  log, set camera.result, DROP THROUGH -------+--+
           |    +--------------------+-------------------------+  |
           |                         v                            |
           |                      TRACK  <--------------------------+
           |                         |    accumulator running
           |                         |    radio: OFF or AP (D8)
           |                         |
           |   stall / encoder divergence / battery low / envelope
           |                         +----------------> SAFE_STOP
           |                         v stop_time reached        |
           |                      CAM_STOP   best-effort, 30 s  |
           |                         |       radio: STA(gopro)  |
           |                         v                          v
           |                      REWIND <----------------------+
           |                         |  moveToForward(start), deadline 8 min
           |                         v
           +---- mechanical ----  write night report, re-arm alarm --> IDLE
```

### `camera_policy` — the D2 knob

| Value | Behaviour |
|---|---|
| `none` | CAM_SEQUENCE skipped entirely. **Bench repeatability runs.** |
| `best_effort` | **Default.** Failure is logged, the night tracks anyway. |
| `required` | Failure means the night is abandoned, back to IDLE. |

A schedule night may override the global default. `required` exists for the
future case where the frames are the whole point and 9 Wh of tracking without
them is waste; it is not the default now.

### Rules baked into the FSM

- **Every state has a wall-clock deadline** whose expiry leads somewhere safe.
  The deadline is checked in the FSM tick, never inside a network call. A
  `WiFi.begin()` against a camera that never woke sits there forever otherwise.
- **`SAFE_STOP` is not `CAM_STOP`.** The abort path stops the motor *first*, then
  deals with the camera best-effort with short timeouts — whatever triggered the
  abort may be the same thing hanging the network.
- **FAULT is only for damage or impossibility**: encoder not responding at boot,
  commanded/encoder divergence past threshold, travel envelope violation. Camera
  trouble, low battery and a bad schedule are all *skipped nights*, not faults.
- **Persist on transition, not on tick.** `{state, pos_usteps, night_index,
  last_completed_utc, fault_code}` to NVS. A dozen writes a night — nothing for
  flash wear.
- **Persist position even though the encoder is absolute.** A disagreement
  between "where I thought I was" and "where the magnet says I am" is the single
  most informative diagnostic this machine can produce: it means the train
  slipped or a coupling let go.

### Divergence thresholds

| | Value |
|---|---|
| AS5600 resolution | 0.088° |
| Backlash | 0.208° |
| **Warn** (log, keep tracking) | 0.5° |
| **Fault** (SAFE_STOP) | 2.0° |

### TIME_SYNC — and why it is not allowed to fail

On entry it powers the GPS (GPIO 17), reads NMEA until it has a 3-D fix with a
sane HDOP, then:

1. **Sets the DS3231** from GPS UTC and records `rtc_drift_s` — how far the
   RTC had wandered since the last sync. That residual is a free nightly
   measurement of your crystal, and it is what turns "±2 ppm nominal" into a
   number you actually know.
2. **Takes latitude and longitude** from the fix and uses them for tonight's
   twilight calculation, overriding `site` in the schedule. The tracker
   becomes location-aware — move it and the times follow.
3. **Optionally measures PPS**: count `esp_timer` microseconds across N pulse
   edges to get the crystal's real ppm error.
4. **Powers the GPS down.** It draws 30–45 mA and has nothing to do until
   tomorrow.

`gps_policy` mirrors `camera_policy` and defaults to **`best_effort`**: no fix
in 120 s means log it, keep the DS3231's time and the last known position, and
track anyway. A GPS that cannot see sky must never cost you a night — which is
exactly why the RTC is still on the board.

### Where it is: the GPS site, and LOCATE at power-on (2026-11-29)

A schedule is composed at home and run wherever the tracker is set up, so the
schedule's `site` is only the fallback. Every fix (LOCATE or TIME_SYNC) sets
the site the twilight sums use, and it is **kept across sleeps and reboots**
(`Persist.site`): later nights' wakes and times come from it even on a night
with no fix. Uploading a schedule does not change it.

A **power-on** (not a sleep wake, not a mid-night reboot) is a new setup,
perhaps somewhere else, so after HOME the FSM enters **LOCATE**: GPS on, up to
`locate_ms` (10 min, a cold start) for a fix, then the site and the DS3231 are
set and it goes to IDLE to plan the first wake. No fix: the old site is
dropped (it may be another trip's), the schedule's site is used, and the
night's TIME_SYNC tries again. A night already due skips LOCATE.

### Bench commands that serve D2

- `POST /api/command {test_track, duration_min}` — enter TRACK immediately with
  `camera_policy: none`. Straight repeatability of the drive.
- `POST /api/command {repeat_test, cycles, track_min}` — N × (orient → short
  track → rewind → read encoder at the start angle). Reports mean and σ of the
  **return error in arcsec**. This measures backlash discipline, train
  repeatability and slip in one number, and it is the number that tells you
  whether `BACKLASH_USTEPS` is right.

### Radio mode is a state attribute, never set ad hoc

`WIFI_AP_STA` exists but the AP and STA **must share a channel**. When the STA
joins the GoPro's AP, the softAP silently hops to the GoPro's channel and every
connected phone drops. Do not treat AP+STA as a capability. One function
transitions `radio_mode`; the state table declares what each state requires.

---

## 4. Pin map — as built

**Board: ideaspark ESP32 + 0.96" SSD1306 OLED, 30-pin (DOIT DevKit V1 layout),
CH340, micro-USB. Controller PCB Rev C.** This table is generated into the
board from `hardware/design.py` (`ESP32_LEFT` / `ESP32_RIGHT`); change it there.

> ### Pin check result (2026-09-27, `firmware/pincheck`)
>
> Chip ESP32-D0WD-V3 rev 3, dual core, 4 MB flash, **no PSRAM** (WROOM-class,
> so GPIO 16/17 are free). The on-board **OLED answers at `0x3C` on GPIO 21/22**
> and nothing answers on 4/15 or 5/4 -- the OLED shares the sensor I²C bus
> (`0x3C`, `0x68`, `0x36` coexist) and GPIO 4 stays free for `WAKE`.

The module's **left column is the board's upper row** (driver, camera, divider,
status LED) and its **right column the lower row** (everything bound for the
bottom connector strip). Through-hole pin rows cannot be crossed, so this split
is structural, not cosmetic -- see *Why the rows matter* below.

| GPIO | Net | To | Notes |
|---|---|---|---|
| 25 | `STEP` | TMC2209 STEP | upper row |
| 26 | `MOT_DIR` | TMC2209 DIR | upper row; written only by `moveToForward()` |
| 27 | `TMC_EN` | TMC2209 EN | upper row; active low |
| 33 | `ESP_TX` | TMC2209 PDN_UART via R7 1 kΩ | upper row; single-wire UART, ESP32 transmits |
| 14 | `TMC_UART` | TMC2209 PDN_UART, direct | upper row; ESP32 receives |
| 36 | `TMC_DIAG` | TMC2209 DIAG (J5 flying lead) | upper row; StallGuard. Input-only, R9 10k pull-down |
| 32 | `CAM_EN` | camera 5 V switch, Q3 -> Q2 | upper row |
| 34 | `VBAT_SENSE` | R14/R15 divider | upper row; input-only, **no internal pull-up** |
| 13 | `LED_ST` | status LED3 via R8 | upper row |
| 39, 35 | `SPARE39`, `SPARE35` | spare header J11 | upper row; both input-only |
| 21 | `SDA` | I²C: DS3231 `0x68`, AS5600 `0x36`, OLED `0x3C`, J10 | lower row |
| 22 | `SCL` | I²C | lower row; run the bus at 400 kHz |
| **4** | `WAKE` | DS3231 INT + config button SW1 | lower row; wired-OR, R12 4.7 kΩ pull-up. RTC-capable (`ext0`) |
| 19 | `HOME` | opto home flag J8 | lower row; R13 10 kΩ pull-up |
| 23 | `PPS` | GPS PPS (J9 pin 1) | lower row |
| **5** | `ESP_TX_GPS_RX` | J9 pin 3, the module's RXD | lower row; ESP32 transmits. Strapping pin, idles high as TX |
| **18** | `GPS_TX_ESP_RX` | J9 pin 4, the module's TXD | lower row; ESP32 receives |
| **17** | `GPS_EN` | GPS 5 V switch, Q5 -> Q4 | lower row; GPS off while it floats at boot |
| 16, 15 | -- | free | lower row; 15 is a strapping pin |
| 2 | -- | **avoided** | must be low to enter download mode; a pull-up breaks USB flashing |
| 12, 0, 1, 3 | -- | unused | 12/0 strapping, 1/3 = USB serial |
| -- | *compass (v2)* | I²C, `0x0D` / `0x1E` | no conflict |

> ### What changed from Rev B (the 38-pin board)
>
> | Signal | Rev B | Rev C | Why |
> |---|---|---|---|
> | TMC UART (`ESP_TX` / `TMC_UART`) | 17 / 16, lower row | **33 / 14, upper row** | the driver is on the upper side; no crossing |
> | `TMC_DIAG` | 39 | **36** | both input-only; 36 is where the 30-pin row puts it |
> | `LED_ST` | 15, lower row | **13, upper row** | beside its LED, and off a strapping pin |
> | `GPS_EN` | 2 | **17** | GPIO 2 must stay free for download mode |
> | GPS UART nets | `GPS_TX` / `GPS_RX` (TX wired to TX) | **`ESP_TX_GPS_RX` / `GPS_TX_ESP_RX`** | named by direction; ESP32 TX now reaches the module's RXD |
> | Spare header J11 | 6 pins: 33, 14, 13, 36 | **4 pins: 39, 35** | the upper row's two free pins |
>
> `WAKE` (4), `PPS` (23), `HOME` (19), I²C (21/22), `STEP`/`DIR`/`EN`
> (25/26/27), `CAM_EN` (32) and `VBAT_SENSE` (34) are unchanged.

> ### Why the rows matter
>
> On a through-hole board the ESP32's two header rows are **walls**: 2.54 mm
> pitch with ~1.7 mm pads leaves a 0.84 mm gap, and a 0.3 mm track needs
> 0.9 mm to pass legally -- so no signal can cross a pin row *on either
> layer*, because through-hole pads block both. Everything crossing has to go
> the long way round the module's ends. So nothing is made to cross: signals
> bound for the bottom connector strip live on the lower row, and everything
> serving the driver, the camera and the power input on the upper row.
Avoid GPIO 6–11 (flash) and 0 / 12 / 15 (strapping).

### The GPIO 4 wired-OR — why one pin takes both wake sources

ESP32 `ext0` wakes on **one** pin. `ext1` offers `ALL_LOW` or `ANY_HIGH`, and two
independent active-low sources fit neither. The clean answer needs no extra parts:

**The DS3231 INT is open-drain and a button to ground is effectively open-drain.
Tie both to GPIO 4 with a single 4.7 kΩ pull-up.** Either one pulls the line low
and wakes the ESP32 through `ext0`.

Disambiguate in software on wake:

```
read DS3231 status register
  alarm flag set   -> it was the alarm; clear the flag
  flag clear       -> it was the button
```

The second input pin this section originally called for has been dropped: a
two-terminal switch cannot drive two nets, and the software already tells the
two sources apart from the alarm flag. One pin, one pull-up, zero extra parts.

### The OLED

An asset — it means you can see what the machine is doing without a phone. Two
rules:

- **Display during TRACK is a config flag, `oled_on_while_tracking`.** It is a
  blue-white light source near a lens doing wide-field astrophotography, so the
  default was off. With the panel mounted on the **underside of the faceplate,
  facing away from the lens**, leaving it on is a reasonable call and the flag
  defaults to on for this build.

  > One geometric caveat before you rely on it. The camera rotates through
  > ~180° over a night and the enclosure does not. If the display is fixed to
  > the baseplate, "opposite the lens" holds at **one point in the sweep** —
  > by dawn the lens has swung 180° round and may be looking back toward it.
  > If the display rides on the rotating camera platform, the geometry holds
  > all night. Worth checking which one you have; if it is the fixed case,
  > dimming the panel or blanking it after 30 s of no button press keeps the
  > diagnostic value without the risk.
- **Issue the SSD1306 display-off command before deep sleep.** The panel draws
  even when the content is static.

Cost when on: ~0.05 W, ~0.6 Wh over a night. Update at 1–2 Hz, not faster — a
full 1024-byte frame at 400 kHz is ~26 ms of bus time. That blocks the I²C task
but **not** the step ISR, which never touches I²C.

Suggested pages, cycled by the button: `STATE + countdown` / `encoder angle + AGC
+ magnitude` / `battery + RTC` / `last night result`.

### Wiring rules that kill drivers if ignored

100 µF low-ESR across VMOT right at the TMC2209; common ground between ESP32 and
driver; never unplug the motor with power applied; TMC2209 VDD from **3.3 V**,
not 5 V.

---

## 5. Time, schedule, and validation

### Two clocks, never mixed

| Clock | Job | Why |
|---|---|---|
| **DS3231** | wall clock, alarms, schedule | ±2 ppm, battery-backed, survives deep sleep |
| **`esp_timer`** | step phase within one night | 64-bit µs, monotonic, ±20 ppm crystal |

The ESP32's own RTC in deep sleep runs off a ~150 kHz RC oscillator at roughly
±5% — ±40 minutes across a winter day. Useless for "wake at dusk". The DS3231 is
not optional.

> **Rule: never discipline the step accumulator to the DS3231.** A 1-second
> resolution reference correcting a 20 ppm crystal injects far more error than it
> removes. Wall clock and step phase are separate concerns; coupling them is how
> you get a drift bug you cannot reproduce. (A GPS PPS edge *can* legitimately
> discipline the rate in v2 — 1 ppm in a few minutes of averaging — but even then
> it corrects **rate between nights**, never **phase mid-track**.)

For scale: 20 ppm over a 12 h run is 0.86 s = **3.6 arcsec** at the output,
accumulated across the whole night. Three orders of magnitude below polar
alignment error. Leave it alone.

### Schedule format — intent, not just timestamps (D5)

```json
{
  "version": 1,
  "site": { "lat": 0.0000, "lon": 0.0000, "tz_offset_min": -480 },
  "defaults": {
    "start": { "event": "dusk_astronomical", "offset_min": 10 },
    "stop":  { "event": "dawn_astronomical", "offset_min": -10 },
    "start_angle_deg": -90.0,
    "camera": "nightlapse_30s_iso800",
    "camera_policy": "best_effort"
  },
  "nights": [
    { "date": "2026-09-18" },
    { "date": "2026-09-19", "start": { "utc": "2026-09-20T04:15:00Z" } },
    { "date": "2026-09-20", "skip": true }
  ],
  "repeat_after_list": true
}
```

`site` is a placeholder — put your own latitude and longitude in before the
first night, because the twilight times are computed from them.

The NOAA solar position algorithm is ~40 lines of `double` and resolves twilight
to well under a minute — ample against the lead time. `repeat_after_list` is what
keeps the device running past the three explicit nights, which is what makes the
solar panel worth having. An explicit `utc` overrides the computed event.

### Validation — four layers, and the fourth is the one that matters

1. **Parse.** ArduinoJson, fixed document size. Reject oversized input before it
   touches the filesystem.
2. **Schema and range.** lat ∈ [−90, 90], offsets ±180 min, known camera profile
   name, known `camera_policy`.
3. **Semantic.** stop > start; duration < 16 h; nights ascending and
   non-overlapping; date resolves to a real date.
4. **Mechanical envelope.**
   `start_angle + duration × sidereal_rate ≤ TRAVEL_MAX_DEG`.
   A schedule that fails this is hardware-damaging. Refuse it at upload with a
   readable reason.

Validation runs **at upload** — returning the full error list so you fix it on the
phone — **and again at every boot**, because half-written flash is exactly the
failure mode the ESP32 was chosen to survive.

**High-latitude edge case:** astronomical twilight has *no solution* above ~49°
in summer. The solver must return "no such event" rather than a garbage number.
Policy: fall back to nautical, then civil, then skip the night with a logged
reason.

### Storage

LittleFS, written atomically — `schedule.json.tmp` → fsync → rename. Keep
`schedule.good.json` as the last version that both validated *and* survived a
full night, and fall back to it on load failure. A device that comes up after a
brownout with a corrupt schedule and no fallback does nothing until you drive out
to it.

---

## 6. Camera layer (D6)

**Never hardcode a gpControl setting ID.** `camera_profile.json` on LittleFS maps
logical names to whatever this specific HERO6 firmware uses:

```json
{
  "model": "HERO6", "fw": "<from status>",
  "mac": "AA:BB:CC:DD:EE:FF",
  "commands": {
    "shutter_on":  "/gp/gpControl/command/shutter?p=1",
    "shutter_off": "/gp/gpControl/command/shutter?p=0",
    "sleep":       "/gp/gpControl/command/system/sleep",
    "mode_nightlapse": "/gp/gpControl/command/mode?p=0&sub_mode=4"
  },
  "settings": {
    "nightlapse_shutter":  { "id": 31, "values": { "30s": 8 } },
    "nightlapse_interval": { "id": 32, "values": { "continuous": 0 } },
    "iso_max":             { "id": 24, "values": { "800": 3 } }
  },
  "status_keys": { "recording": 8, "battery": 2, "sd_remaining": 54 }
}
```

**Those IDs are placeholders.** The `discover` command joins the camera,
`GET /gp/gpControl`, dumps the whole settings tree to LittleFS and serves it at
`GET /api/camera/dump`. Read it on the laptop, fill in the profile, done — that
is HARDWARE.md open item #1 turned into a firmware feature you run once.

A `Camera` interface with three implementations:

| Impl | Use |
|---|---|
| `GoProHero6` | the real thing, over `gpControl` |
| `FakeCamera` | canned status — everything above the interface is testable today |
| `NoCamera` | `camera_policy: none`; bench runs, and the seam where other bodies land (D2) |

The other two hardware unknowns become **config, not code**:

- **Standby draw** → boolean `camera_rail_off_during_day`. The GPIO 32 load
  switch already exists to make this a runtime choice. Measure later, flip it.
- **Does WoL work** → `CAM_WAKE` sends the magic packet 3×, then power-cycles the
  rail via GPIO 32 and retries. If WoL turns out unreliable, the rail cycle *is*
  the wake mechanism and the state machine does not change shape.

> **New unknown to verify early:** does the HERO6 keep its AP up and rejoinable
> after the ESP32 disconnects mid-record? If it drops WiFi while recording, the
> dawn stop cannot be issued and the fallback is cutting the load switch — which
> loses the last file. Cheap to test, and it changes the design.

---

## 7. Status and API (D7)

```
GET  /api/status          the struct, ~1 Hz polling
GET  /api/schedule        current, plus validation state
PUT  /api/schedule        upload; 200 + normalized, or 422 + error list
POST /api/command         {jog, goto, home, stop, test_track, repeat_test,
                           test_camera, discover, sleep_now}
GET  /api/log?since=N     ring buffer, NDJSON
GET  /api/night/last      last night report;  /api/night/list for the last 10
GET  /api/camera/dump     raw gpControl tree
POST /api/time            set DS3231 from the browser's clock
```

**Polling, not WebSocket, not SSE.** 1 Hz GET of ~400 bytes. A phone that locks
its screen, a backgrounded tab or a client walking out of range all recover with
zero connection state.

**The page is static.** `index.html` gzipped on LittleFS, far-future cache
headers, all dynamics from `/api/status`. No templating, no string building in
C++, and the UI can be developed against a mock JSON file in a browser with no
ESP32 attached.

### The status struct is the contract

```
state, state_entered_s, deadline_remaining_s, fault_code, fault_text,
pos_usteps, pos_deg, encoder_deg, encoder_err_deg, encoder_agc, encoder_magnitude,
tracking_elapsed_s, tracking_remaining_s, target_minus_actual_usteps,
rtc_utc, rtc_temp_c, rtc_lost_power, rtc_drift_s,
gps: { policy, powered, fix, sats, hdop, lat, lon, utc, pps_ppm, last_error },
battery_v, battery_pct,
camera: { policy, powered, awake, recording, battery_pct, sd_free_mb, last_error },
schedule: { valid, nights_loaded, next_start_utc, next_stop_utc, source },
radio: { mode, ssid, rssi, clients },
uptime_s, boot_count, free_heap, littlefs_free
```

Three fields earn their place specifically:

- **`encoder_agc` / `encoder_magnitude`** — the AS5600 reports "too far / too
  close" as a number. Put them on the front page of the UI *and* on the OLED
  during assembly. It converts an eyeballed air gap into a reading.
- **`target_minus_actual_usteps`** — the servo error from §2. Steady state
  oscillates 0–1. Anything large means something is starving the step task, and
  there is no other way to see it.
- **`camera.policy`** — so a bench run that is deliberately camera-less is never
  mistaken for a camera that failed.
- **`rtc_drift_s` and `gps.pps_ppm`** — the two numbers that tell you what your
  timebase is actually doing, rather than what the datasheet claims. Watch them
  across a few nights before deciding the clock needs any correction at all.

### The night report is the real product

You are asleep while this runs. On entering IDLE, write one JSON record: planned
vs. actual start/stop, max encoder divergence, min battery voltage, camera
battery at start and end, frame count if status exposes it, `camera.result`, and
every warning. When the tracker does something odd on Tuesday you want Tuesday's
file, not a guess.

---

## 8. Build setup — PlatformIO (D9)

```
firmware/
  platformio.ini
  src/main.cpp
  include/config.h            pins, travel limits, thresholds — one place
  lib/
    motion/    StepEngine, RateProfile, moveToForward
    hal/       Ds3231, As5600, Tmc2209, Battery, Oled, LoadSwitch
    app/       Fsm, Schedule, Solar, Status, NightLog
    net/       WebApi, RadioMode, Camera + GoProHero6 / FakeCamera / NoCamera
  data/        index.html.gz, schedule.json, camera_profile.json
  test/
    test_solar/  test_schedule/  test_fsm_sim/
  sidereal_drive/sidereal_drive.ino    reference artefact, not a build target
```

```ini
[env:esp32-oled]
platform      = espressif32
board         = esp32dev
framework     = arduino
monitor_speed = 115200
upload_speed  = 460800            ; CH340 — drop to 115200 if uploads fail
board_build.filesystem = littlefs
build_flags   = -DCORE_DEBUG_LEVEL=3
lib_deps =
  bblanchon/ArduinoJson @ ^7.1.0
  teemuatlut/TMCStepper @ ^0.7.3
  adafruit/Adafruit SSD1306 @ ^2.5.9
  adafruit/Adafruit GFX Library @ ^1.11.9
  mathieucarbou/ESPAsyncWebServer @ ^3.1.0

; Host-side tests. This is the env that makes a 3-night schedule
; validate in seconds instead of three days.
[env:native]
platform       = native
test_framework = unity
build_flags    = -DSIM_BUILD -std=gnu++17
```

Write the **AS5600 driver by hand** (~30 lines of raw I²C). The libraries mostly
omit `AGC` and `MAGNITUDE`, which are the two registers that make the magnet gap
measurable rather than guessed.

Filesystem upload is `pio run -t uploadfs` and is a **separate step** from the
firmware upload — easy to forget after editing `data/`.

CH340 notes: Windows needs the CH340 driver; set `upload_port = COMx` if
auto-detect picks the wrong port; if the auto-reset circuit misbehaves, hold BOOT
during the "Connecting..." dots.

### The simulator is the thing to push hardest on

`test_fsm_sim` runs the FSM on the host against a fake clock at 1000×, a
`FakeCamera` and a fake encoder. You cannot debug a 3-day schedule in real time,
and every bug in this device manifests between midnight and dawn when you are not
watching. Cases that belong in it from day one:

- camera fails at every stage → night still tracks (D2)
- brownout at 02:00 → resume mid-track at the right position
- schedule that violates the travel envelope → refused
- astronomical twilight with no solution → falls back, then skips with a reason
- stop_time crosses a DST boundary / a month end / a year end
- battery drops below threshold mid-track → SAFE_STOP, camera stopped, rewound

---

## 9. Open items

**Firmware**

- [x] ~~**Slice 0, step 1: verify the OLED board pinout**~~ -- done 2026-09-27: OLED on 21/22, no PSRAM (§4)
- [x] ~~Confirm the module is WROOM-32, not WROVER~~ -- pin check 2026-09-27: no PSRAM
- [ ] Measure the real cable arc, set `TRAVEL_MIN_DEG` / `TRAVEL_MAX_DEG`
- [x] ~~Set `BACKLASH_USTEPS` from a `repeat_test` run~~ -- 2026-11-22: 0.44 deg is ample at park (docs/calibration/); recheck on the bearing build
- [ ] Choose the AS5600 magnet orientation so the working arc clears the 0/4095 wrap

**Hardware** — carried from HARDWARE.md §6

- [ ] Dump `/gp/gpControl` from the actual HERO6 → fills `camera_profile.json`
- [ ] Measure HERO6 standby draw → sets `camera_rail_off_during_day`
- [ ] Confirm WoL wakes the camera reliably
- [ ] **New:** does the HERO6 keep its AP rejoinable after the ESP32 disconnects
      mid-record? (§6)
- [ ] Cable routing for 180.5° of sweep — slack loop (v1) vs slip ring
- [ ] Battery vs battery + solar

**GPS (now v1)**

- [x] ~~GPS module~~ — GY-NEO6MV2 on the board: PPS on GPIO 23, UART on 5/18,
      switched 5 V feed on GPIO 17
- [ ] **Solder the PPS flying lead** at the module's PPS LED — its 4-pin header
      does not bring TIMEPULSE out (§1)
- [ ] Mount the antenna where it can see sky: ceramic face UP in the PCB-box
      lid pocket (printed PLA/PETG passes L1; no CF/metal-filled filament,
      metallic paint or plates over it). u.FL: press straight down, lift
      straight up, ~30 mating cycles
- [ ] Implement `TIME_SYNC` and watch `rtc_drift_s` for a few nights before
      deciding the clock needs any correction at all

**v2**

- [ ] Compass on the existing I²C bus for polar alignment assist
- [ ] Slip ring → forward-only operation, no direction reversal ever (D3)
