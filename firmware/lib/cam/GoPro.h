// =====================================================================
//  GoPro -- the HERO5/6-family gpControl sequences (FIRMWARE.md s6) over a
//  small Io interface, so the logic is host-tested against a simulated
//  camera (test/test_cam) and the ESP32 supplies WiFi + HTTP + UDP + the
//  rail switch (src/EspCamera.cpp, run in a task on core 0: these calls
//  BLOCK for up to http_timeout_ms each, which the FSM never may).
//
//    wake()       Bluetooth first (profile ble_wake + a stored bond): switch the
//                 camera's AP on, which also boots a camera that is off. Then
//                 wait for the STA join; status answers -> awake. Else
//                 wake-on-LAN x3 (UDP 9, unicast + broadcast) and poll; still
//                 nothing -> cycle the camera rail (GPIO 32) and try once more
//    configure()  the camera clock (profile set_time: local time from the
//                 tracker's GPS-set RTC, best effort), then the mode command,
//                 every profile setting, then READ BACK the status/settings and
//                 fail on any mismatch, with which one
//    start()      shutter on, until the recording key reads 1
//    stop()       shutter off, until it reads 0; then sleep (profile)
//    discover()   /gp/gpControl/info, /status and the whole /gp/gpControl
//                 settings tree, each saved through Io::save()
//
//  Every loop checks Io::cancelled() and its own deadline; nothing waits
//  forever. Camera status is kept in state() for /api/status.
// =====================================================================
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include "CamProfile.h"
#include "Platform.h"

namespace cam {

struct Io {
  virtual uint64_t ms() = 0;
  virtual void     delay(uint32_t ms) = 0;
  virtual bool     joined() = 0;                       // STA associated, IP up
  // GET http://10.5.5.9<path>: HTTP status, or -1 when nothing answered
  virtual int      get(const char *path, std::string *body, uint32_t timeout_ms) = 0;
  // GET and stream the body into a file; bytes written, or -1
  virtual long     save(const char *path, const char *file, uint32_t timeout_ms) = 0;
  virtual bool     wol(const uint8_t mac[6]) = 0;
  virtual void     rail(bool on) = 0;
  // Bluetooth: reconnect with the stored bond and switch the camera's Wi-Fi AP on.
  // true = the camera acknowledged. Default: no BLE (host tests, no bond).
  virtual bool     bleApOn(char *err, size_t n) { (void)err; (void)n; return false; }
  virtual bool     bleBonded() { return false; }
  // Bluetooth shutter (03 01 01 0x): the stop's last resort when Wi-Fi cannot be had
  virtual bool     bleShutter(bool on, char *err, size_t n) { (void)on; snprintf(err, n, "no Bluetooth"); return false; }
  // Bluetooth pairing (camera in Connect > Connect New Device > GoPro App): bond, keep
  // the link open, and return once bonded; blePairEnd() drops the link afterwards.
  virtual bool     blePairBegin(char *err, size_t n) { snprintf(err, n, "no Bluetooth"); return false; }
  virtual void     blePairEnd() {}
  virtual bool     cancelled() { return false; }
  // the tracker's UTC (seconds) for setting the camera clock; 0 = not known
  virtual int64_t  utc() { return 0; }
  virtual ~Io() {}
};

struct State {
  bool     reachable = false;     // the last status call answered
  bool     asleep = false;        // ...but only with {"state":{"shutdown_pending":true}}
  bool     recording = false;
  int      battery_pct = -1;
  long     sd_free_kb = -1;
  int      mode = -1, submode = -1;
  uint32_t wakes_by_wol = 0, wakes_by_rail = 0;
  uint32_t ble_ap_on = 0, ble_fails = 0;     // BLE AP-on acknowledged / failed
  char     ble_error[64] = {};
  char     error[80] = {};
  char     clock[64] = "not set";     // the last camera-clock step, for /api/status
};

// the HERO5/6 date_time encoding: %YY%MM%DD%HH%MM%SS, each a hex byte, year - 2000
void formatGpDateTime(int64_t local, char *out, size_t n);
bool parseGpDateTime(const char *s, int64_t *local);

class GoPro {
 public:
  GoPro(Io &io, const Profile &p) : io_(io), p_(p) {}
  app::Op wake();
  // the profile's settings, then the named preset's (null/"" = none). A profile with
  // presets refuses a name it does not have: the night's intent is not silently dropped.
  app::Op configure(const char *preset = nullptr);
  app::Op start();
  app::Op stop();
  app::Op discover(long *bytes);
  // one-time GoPro App pairing: BLE bond, join the camera AP, /wireless/pair/complete
  app::Op pair();
  const State &state() const { return st_; }
  bool status();                 // one status read into state(); false if no answer

 private:
  void setClock();               // best effort: a wrong clock never costs the night
  bool waitJoin(uint64_t until);
  void bleWake();
  bool waitAwake(uint64_t until);
  bool awakeNow();
  bool waitRecording(bool want, uint32_t within_ms);
  bool bleStop();                // the shutter off over BLE, if bonded (unverified)
  bool cmd(const char *path);
  app::Op apply(const Setting *s, int n);
  app::Op readBack(const Setting *s, int n, const Preset *overrides = nullptr);
  app::Op fail(const char *fmt, ...);
  Io &io_;
  const Profile &p_;
  State st_;
  std::string last_;             // the last status body (settings read-back)
};

}  // namespace cam
