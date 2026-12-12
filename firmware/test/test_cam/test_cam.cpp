// The GoPro sequences against a simulated HERO6. Run:  pio test -e native
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <map>
#include "CamProfile.h"
#include "GoPro.h"

using namespace cam;
using app::Op;

// ---- a HERO6 as the protocol sees it --------------------------------------------
struct FakeHero : Io {
  uint64_t t = 0;
  bool powered = true;
  bool awake = true;
  bool ap_in_sleep = true;        // the AP stays up while asleep (WoL works through it)
  bool wol_works = true;
  bool sleep_answers = false;     // asleep, status still answers 200 {"state":{"shutdown_pending":true}}
  bool wakes_on_power = false;    // rail on -> the camera boots by itself
  bool drop_ap_recording = false; // the open question in FIRMWARE.md s6
  int  clamp_id = -1, clamp_to = 0;   // a setting the camera silently changes
  int  refuse_id = -1;
  bool recording = false;
  uint32_t finish_ms = 0;         // shutter off -> still recording this long (a night lapse finishing its exposure)
  uint64_t off_at = 0;
  int  mode = 0, submode = 0;
  std::map<int, int> settings;
  uint64_t wake_at = 0, rail_on_at = 0;
  int  wols = 0, rails = 0, sleeps = 0;
  uint64_t cancel_at = 0;
  // Bluetooth (2026-12-01): a bonded camera switches its AP on (and boots) on 03 17 01 01
  bool ble_bond = false, ble_works = true, ble_ap = false, pair_ok = true;
  int  ble_calls = 0, pair_begins = 0, pair_ends = 0, pair_completes = 0;

  bool ble_ap_revives = true;     // BLE AP-on brings back an AP that went while recording
  int  ble_shutters = 0;
  uint64_t http_dead_until = 0;   // joined, but HTTP times out until then (Dec 5 07:01)
  // the camera clock (Dec 11): local seconds at cam_clock_t, running with t
  int64_t  utc0 = 0;              // the tracker's UTC at t = 0; 0 = unknown
  int64_t  cam_clock = 1500000000; uint64_t cam_clock_t = 0;
  bool     refuse_clock = false;
  int      clock_sets = 0;
  std::string last_set;
  int64_t utc() override { return utc0 ? utc0 + (int64_t)(t / 1000) : 0; }
  bool apUp() {
    return powered && (awake || ap_in_sleep || ble_ap) && !(drop_ap_recording && recording && !(ble_ap && ble_ap_revives));
  }
  bool bleBonded() override { return ble_bond; }
  bool bleShutter(bool on, char *err, size_t n) override {
    ble_shutters++; t += 3000; tick();
    if (!ble_works) { snprintf(err, n, "camera not reachable over BLE"); return false; }
    if (on) recording = true; else recording = false;
    return true;
  }
  bool bleApOn(char *err, size_t n) override {
    ble_calls++; t += 3000; tick();
    if (!ble_works) { snprintf(err, n, "camera not reachable over BLE"); return false; }
    ble_ap = true;
    if (!awake && !wake_at) wake_at = t + 5000;          // it boots
    return true;
  }
  bool blePairBegin(char *err, size_t n) override {
    pair_begins++; t += 8000;
    if (!pair_ok) { snprintf(err, n, "no GoPro accepted pairing"); return false; }
    ble_bond = true;
    return true;
  }
  void blePairEnd() override { pair_ends++; }
  void tick() {
    if (wake_at && t >= wake_at) { awake = true; wake_at = 0; }
    if (off_at && t >= off_at) { recording = false; off_at = 0; }
  }
  uint64_t ms() override { return t; }
  void delay(uint32_t d) override { t += d; tick(); }
  bool joined() override { tick(); return apUp(); }
  int get(const char *path, std::string *body, uint32_t) override {
    t += 50; tick();
    if (t < http_dead_until) { t += 2000; return -1; }
    std::string p = path;
    if (apUp() && !awake && sleep_answers && p == "/gp/gpControl/status") {   // the real HERO5, asleep
      *body = "{\"state\":{\"shutdown_pending\":true}}";
      return 200;
    }
    if (!apUp() || !awake) { t += 2000; return -1; }        // nobody answers: a timeout
    if (p == "/gp/gpControl/status") {
      char b[512];
      std::string sets;
      for (auto &kv : settings) { char e[24]; snprintf(e, sizeof e, ",\"%d\":%d", kv.first, kv.second); sets += e; }
      char clk[24];
      formatGpDateTime(cam_clock + (int64_t)((t - cam_clock_t) / 1000), clk, sizeof clk);
      snprintf(b, sizeof b, "{\"status\":{\"10\":%d,\"70\":87,\"54\":31000000,\"43\":%d,\"44\":%d,\"40\":\"%s\"},\"settings\":{\"0\":0%s}}",
               recording ? 1 : 0, mode, submode, clk, sets.c_str());
      *body = b;
      return 200;
    }
    if (p == "/gp/gpControl/info") { *body = "{\"info\":{\"model_name\":\"HERO6 Black\",\"firmware_version\":\"HD6.01.02.01.00\"}}"; return 200; }
    if (p.rfind("/gp/gpControl/command/sub_mode?mode=", 0) == 0) {
      sscanf(path, "/gp/gpControl/command/sub_mode?mode=%d&sub_mode=%d", &mode, &submode);
      return 200;
    }
    int id, val;
    if (sscanf(path, "/gp/gpControl/setting/%d/%d", &id, &val) == 2) {
      if (id == refuse_id) return 403;
      settings[id] = id == clamp_id ? clamp_to : val;
      return 200;
    }
    if (p == "/gp/gpControl/command/shutter?p=1") { if (recording) return 403; recording = true; return 200; }   // the HERO5 refuses it mid-record
    if (p == "/gp/gpControl/command/shutter?p=0") { if (finish_ms) off_at = t + finish_ms; else recording = false; return 200; }
    if (p.rfind("/gp/gpControl/command/setup/date_time?p=", 0) == 0) {
      if (refuse_clock) return 403;
      int64_t v;
      if (!parseGpDateTime(path + 40, &v)) return 400;
      cam_clock = v; cam_clock_t = t; clock_sets++; last_set = path + 40;
      return 200;
    }
    if (p == "/gp/gpControl/command/system/sleep") { awake = false; sleeps++; return 200; }
    if (p.rfind("/gp/gpControl/command/wireless/pair/complete?success=1", 0) == 0) { pair_completes++; return 200; }
    return 404;
  }
  long save(const char *path, const char *, uint32_t) override {
    std::string b;
    if (std::string(path) == "/gp/gpControl") { t += 400; return apUp() && awake ? 64000 : -1; }
    return get(path, &b, 0) == 200 ? (long)b.size() + 100 : -1;
  }
  bool wol(const uint8_t *) override {
    wols++;
    if (powered && apUp() && !awake && wol_works && !wake_at) wake_at = t + 3000;
    return true;
  }
  void rail(bool on) override {
    rails++;
    if (!on) { powered = false; awake = false; recording = false; wake_at = 0; }
    else { powered = true; if (wakes_on_power) wake_at = t + 4000; }
  }
  bool cancelled() override { return cancel_at && t >= cancel_at; }
};

static const char *PROFILE =
  "{\"model\":\"HERO6\",\"wifi\":{\"ssid\":\"GP-test\",\"password\":\"goprohero\"},"
  "\"mac\":\"D6:32:60:AA:BB:CC\","
  "\"commands\":{\"mode\":\"/gp/gpControl/command/sub_mode?mode=2&sub_mode=2\","
  "\"shutter_on\":\"/gp/gpControl/command/shutter?p=1\",\"shutter_off\":\"/gp/gpControl/command/shutter?p=0\","
  "\"sleep\":\"/gp/gpControl/command/system/sleep\"},"
  "\"verify_mode\":{\"mode_key\":43,\"mode\":2,\"submode_key\":44,\"submode\":2},"
  "\"settings\":[{\"name\":\"exposure\",\"id\":31,\"value\":6},{\"name\":\"interval\",\"id\":32,\"value\":0},"
  "{\"name\":\"iso\",\"id\":24,\"value\":0}],"
  "\"status_keys\":{\"recording\":10,\"battery_pct\":70,\"sd_free_kb\":54}}";

static Profile prof() {
  Profile p; app::Messages e;
  TEST_ASSERT_TRUE_MESSAGE(parseProfile(PROFILE, strlen(PROFILE), &p, &e), e.n ? e.msg[0] : "?");
  return p;
}

// ---- the camera clock (Dec 11) ------------------------------------------------
#include "CivilTime.h"
static const char *CLOCKED =
  "{\"model\":\"HERO6\",\"wifi\":{\"ssid\":\"GP-test\",\"password\":\"goprohero\"},"
  "\"commands\":{\"mode\":\"/gp/gpControl/command/sub_mode?mode=2&sub_mode=2\","
  "\"shutter_on\":\"/gp/gpControl/command/shutter?p=1\",\"shutter_off\":\"/gp/gpControl/command/shutter?p=0\","
  "\"set_time\":\"/gp/gpControl/command/setup/date_time?p={datetime}\"},"
  "\"clock\":{\"utc_offset_min\":-480,\"dst\":\"us\"},"
  "\"status_keys\":{\"recording\":10,\"battery_pct\":70,\"sd_free_kb\":54,\"clock\":40}}";

static Profile clocked() {
  Profile p; app::Messages e;
  TEST_ASSERT_TRUE_MESSAGE(parseProfile(CLOCKED, strlen(CLOCKED), &p, &e), e.n ? e.msg[0] : "?");
  return p;
}

void test_us_dst_rule(void) {
  // 2026: DST from Sun Mar 8 02:00 PST (10:00Z) to Sun Nov 1 02:00 PDT (09:00Z)
  int64_t on = toUnix(Civil{2026, 3, 8, 10, 0, 0}), off = toUnix(Civil{2026, 11, 1, 9, 0, 0});
  TEST_ASSERT_FALSE(usDstActive(on - 1, -480));
  TEST_ASSERT_TRUE(usDstActive(on, -480));
  TEST_ASSERT_TRUE(usDstActive(off - 1, -480));
  TEST_ASSERT_FALSE(usDstActive(off, -480));
  // 2027: Mar 14 and Nov 7
  TEST_ASSERT_TRUE(usDstActive(toUnix(Civil{2027, 3, 14, 10, 0, 0}), -480));
  TEST_ASSERT_FALSE(usDstActive(toUnix(Civil{2027, 3, 14, 9, 59, 59}), -480));
  TEST_ASSERT_FALSE(usDstActive(toUnix(Civil{2027, 11, 7, 9, 0, 0}), -480));
  int64_t dec = toUnix(Civil{2026, 12, 11, 22, 0, 0});              // 14:00 PST
  TEST_ASSERT_EQUAL_INT64(dec - 8 * 3600, localUnix(dec, -480, true));
  int64_t jul = toUnix(Civil{2026, 7, 4, 22, 0, 0});                // 15:00 PDT
  TEST_ASSERT_EQUAL_INT64(jul - 7 * 3600, localUnix(jul, -480, true));
  TEST_ASSERT_EQUAL_INT64(jul - 8 * 3600, localUnix(jul, -480, false));
}

void test_gp_datetime_encoding(void) {
  char b[24];
  int64_t t = toUnix(Civil{2026, 12, 11, 14, 5, 9});
  formatGpDateTime(t, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("%1a%0c%0b%0e%05%09", b);
  int64_t back = 0;
  TEST_ASSERT_TRUE(parseGpDateTime("%1A%0C%0B%0E%05%09", &back));    // the camera's upper case
  TEST_ASSERT_EQUAL_INT64(t, back);
  TEST_ASSERT_FALSE(parseGpDateTime("%1a%0d%0b%0e%05%09", &back));   // month 13
  TEST_ASSERT_FALSE(parseGpDateTime("%1a%0c", &back));
}

void test_configure_sets_the_camera_clock_to_local_time(void) {
  Profile p = clocked();
  FakeHero h; h.utc0 = toUnix(Civil{2026, 12, 11, 5, 50, 0});      // 21:50 PST on the 10th
  GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure());
  TEST_ASSERT_EQUAL(1, h.clock_sets);
  TEST_ASSERT_EQUAL_STRING("%1a%0c%0a%15%32%00", h.last_set.c_str());
  TEST_ASSERT_EQUAL_STRING("ok 2026-12-10 21:50:00 local", g.state().clock);
}

void test_camera_clock_follows_daylight_saving(void) {
  Profile p = clocked();
  FakeHero h; h.utc0 = toUnix(Civil{2027, 7, 1, 4, 0, 0});         // 21:00 PDT on Jun 30
  GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure());
  TEST_ASSERT_EQUAL_STRING("ok 2027-06-30 21:00:00 local", g.state().clock);
}

void test_camera_clock_trouble_never_fails_the_configure(void) {
  Profile p = clocked();
  FakeHero h; h.utc0 = toUnix(Civil{2026, 12, 11, 5, 50, 0}); h.refuse_clock = true;
  GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure());
  TEST_ASSERT_EQUAL_STRING("refused (2026-12-10 21:50:00)", g.state().clock);
  FakeHero h2;                                                      // no tracker time
  GoPro g2(h2, p);
  TEST_ASSERT_EQUAL(Op::Ok, g2.configure());
  TEST_ASSERT_EQUAL(0, h2.clock_sets);
  TEST_ASSERT_EQUAL_STRING("skipped: tracker time unknown", g2.state().clock);
  Profile q = prof();                                               // a profile without set_time
  FakeHero h3; h3.utc0 = h.utc0;
  GoPro g3(h3, q);
  TEST_ASSERT_EQUAL(Op::Ok, g3.configure());
  TEST_ASSERT_EQUAL(0, h3.clock_sets);
  TEST_ASSERT_EQUAL_STRING("not configured", g3.state().clock);
}

void test_profile_set_time_needs_a_clock_and_placeholder(void) {
  std::string a = CLOCKED;
  std::string noclk = a; noclk.replace(noclk.find(",\"clock\":{"), strlen(",\"clock\":{\"utc_offset_min\":-480,\"dst\":\"us\"}"), "");
  Profile p; app::Messages e;
  TEST_ASSERT_FALSE(parseProfile(noclk.c_str(), noclk.size(), &p, &e));
  TEST_ASSERT_TRUE(std::string(e.msg[0]).find("clock: missing") != std::string::npos);
  std::string noph = a; noph.replace(noph.find("{datetime}"), 10, "1");
  app::Messages e2;
  TEST_ASSERT_FALSE(parseProfile(noph.c_str(), noph.size(), &p, &e2));
  TEST_ASSERT_TRUE(std::string(e2.msg[0]).find("{datetime}") != std::string::npos);
  std::string baddst = a; baddst.replace(baddst.find("\"us\""), 4, "\"eu\"");
  app::Messages e3;
  TEST_ASSERT_FALSE(parseProfile(baddst.c_str(), baddst.size(), &p, &e3));
}

// ------------------------------------------------------------------------------
void test_profile_parses_and_rejects(void) {
  Profile p = prof();
  TEST_ASSERT_EQUAL_STRING("GP-test", p.ssid);
  TEST_ASSERT_TRUE(p.has_mac);
  TEST_ASSERT_EQUAL_HEX8(0xCC, p.mac[5]);
  TEST_ASSERT_EQUAL(3, p.n_settings);
  TEST_ASSERT_EQUAL(31, p.settings[0].id);
  TEST_ASSERT_EQUAL(45000u, p.wake_ms);

  const char *bad = "{\"wifi\":{\"ssid\":\"x\",\"password\":\"short\"},\"mac\":\"nope\","
                    "\"commands\":{\"shutter_on\":\"gp/no-slash\"},\"settings\":[{\"name\":\"a\"}]}";
  Profile q; app::Messages e;
  TEST_ASSERT_FALSE(parseProfile(bad, strlen(bad), &q, &e));
  std::string all;
  for (int i = 0; i < e.n; i++) { all += e.msg[i]; all += "\n"; }
  TEST_ASSERT_TRUE(all.find("wifi.password") != std::string::npos);
  TEST_ASSERT_TRUE(all.find("mac:") != std::string::npos);
  TEST_ASSERT_TRUE(all.find("commands.shutter_on: must start with '/'") != std::string::npos);
  TEST_ASSERT_TRUE(all.find("commands.shutter_off: missing") != std::string::npos);
  TEST_ASSERT_TRUE(all.find("settings[0].id") != std::string::npos);
  TEST_ASSERT_FALSE(q.valid);
}

void test_wake_already_awake(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(3, h.wols);                        // sent anyway: the status alone is not trusted
  TEST_ASSERT_EQUAL(0, h.rails);
  TEST_ASSERT_EQUAL(87, g.state().battery_pct);
}

void test_wake_by_wol(void) {
  Profile p = prof(); FakeHero h; h.awake = false; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(3, h.wols);
  TEST_ASSERT_EQUAL(0, h.rails);
  TEST_ASSERT_EQUAL(1u, g.state().wakes_by_wol);
  TEST_ASSERT_TRUE(h.t < 15000);
}

void test_wake_a_sleeping_hero5_that_still_answers(void) {
  // HERO5 2026-11-22: asleep after the last stop's sleep command, the AP up, status answering
  // 200 with only shutdown_pending. That must not count as awake.
  Profile p = prof(); FakeHero h; h.awake = false; h.sleep_answers = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(3, h.wols);
  TEST_ASSERT_EQUAL(1u, g.state().wakes_by_wol);
  TEST_ASSERT_FALSE(g.state().asleep);
  TEST_ASSERT_EQUAL(87, g.state().battery_pct);
}

void test_wake_falls_back_to_the_rail(void) {
  Profile p = prof(); FakeHero h; h.awake = false; h.wol_works = false; h.wakes_on_power = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(2, h.rails);                       // off, on
  TEST_ASSERT_EQUAL(1u, g.state().wakes_by_rail);
  TEST_ASSERT_TRUE(h.t <= p.wake_ms);
}

void test_wake_gives_up_inside_its_deadline(void) {
  Profile p = prof(); FakeHero h; h.awake = false; h.wol_works = false; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Fail, g.wake());
  TEST_ASSERT_TRUE(h.t <= p.wake_ms + 5000);
  TEST_ASSERT_EQUAL_STRING("joined the camera AP, but it never answered", g.state().error);
  FakeHero n; n.awake = false; n.ap_in_sleep = false; n.wol_works = false; GoPro g2(n, p);   // asleep, AP off
  TEST_ASSERT_EQUAL(Op::Fail, g2.wake());
  TEST_ASSERT_EQUAL_STRING("could not join the camera AP 'GP-test'", g2.state().error);
}

void test_ble_wakes_a_camera_whose_ap_is_gone(void) {
  // Dec 1 2026: idle HERO5, AP off, WoL and the rail useless; BLE brings it back
  Profile p = prof(); FakeHero h; h.awake = false; h.ap_in_sleep = false; h.wol_works = false; h.ble_bond = true;
  GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(1, h.ble_calls);
  TEST_ASSERT_EQUAL(1u, g.state().ble_ap_on);
  TEST_ASSERT_EQUAL(0, h.rails);
}

void test_ble_skipped_without_a_bond_or_when_disabled(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(0, h.ble_calls);
  p.ble_wake = false; FakeHero h2; h2.ble_bond = true; GoPro g2(h2, p);
  TEST_ASSERT_EQUAL(Op::Ok, g2.wake());
  TEST_ASSERT_EQUAL(0, h2.ble_calls);
  const char *off = "{\"wifi\":{\"ssid\":\"x\",\"password\":\"12345678\"},\"commands\":{\"shutter_on\":\"/a\",\"shutter_off\":\"/b\"},\"ble_wake\":false}";
  Profile q; app::Messages e;
  parseProfile(off, strlen(off), &q, &e);
  TEST_ASSERT_FALSE(q.ble_wake);
}

void test_ble_failure_falls_back_to_wifi(void) {
  Profile p = prof(); FakeHero h; h.awake = false; h.ble_bond = true; h.ble_works = false; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(1u, g.state().ble_fails);
  TEST_ASSERT_EQUAL(1u, g.state().wakes_by_wol);
  TEST_ASSERT_EQUAL_STRING("camera not reachable over BLE", g.state().ble_error);
}

void test_pair_does_the_three_app_steps(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.pair());
  TEST_ASSERT_EQUAL(1, h.pair_begins);
  TEST_ASSERT_EQUAL(1, h.pair_completes);
  TEST_ASSERT_EQUAL(1, h.pair_ends);
  FakeHero n; n.pair_ok = false; GoPro g2(n, p);
  TEST_ASSERT_EQUAL(Op::Fail, g2.pair());
  TEST_ASSERT_EQUAL(0, n.pair_completes);
  TEST_ASSERT_EQUAL_STRING("BLE pairing: no GoPro accepted pairing", g2.state().error);
}

void test_configure_applies_and_reads_back(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure());
  TEST_ASSERT_EQUAL(2, h.mode); TEST_ASSERT_EQUAL(2, h.submode);
  TEST_ASSERT_EQUAL(6, h.settings[31]);
  FakeHero c; c.clamp_id = 31; c.clamp_to = 4; GoPro g2(c, p);   // camera keeps 15 s
  TEST_ASSERT_EQUAL(Op::Fail, g2.configure());
  TEST_ASSERT_EQUAL_STRING("setting exposure (31) reads 4, wanted 6", g2.state().error);
  FakeHero r; r.refuse_id = 24; GoPro g3(r, p);
  TEST_ASSERT_EQUAL(Op::Fail, g3.configure());
  TEST_ASSERT_EQUAL_STRING("setting iso (24=0) refused", g3.state().error);
}

static const char *PRESETS =
  "{\"model\":\"HERO5 Black\",\"wifi\":{\"ssid\":\"GP-test\",\"password\":\"goprohero\"},"
  "\"commands\":{\"mode\":\"/gp/gpControl/command/sub_mode?mode=2&sub_mode=2\","
  "\"shutter_on\":\"/gp/gpControl/command/shutter?p=1\",\"shutter_off\":\"/gp/gpControl/command/shutter?p=0\"},"
  "\"settings\":[{\"name\":\"protune\",\"id\":34,\"value\":1},{\"name\":\"shutter\",\"id\":31,\"value\":6}],"
  "\"presets\":{\"astro_30s\":[{\"name\":\"interval\",\"id\":32,\"value\":3601}],"
  "\"moon_20s_1m\":[{\"name\":\"shutter\",\"id\":31,\"value\":5},{\"name\":\"interval\",\"id\":32,\"value\":60}]},"
  "\"status_keys\":{\"recording\":10}}";

void test_presets_apply_on_top_of_the_shared_settings(void) {
  Profile p; app::Messages e;
  TEST_ASSERT_TRUE(parseProfile(PRESETS, strlen(PRESETS), &p, &e));
  TEST_ASSERT_EQUAL(2, p.n_presets);
  TEST_ASSERT_NOT_NULL(p.preset("moon_20s_1m"));
  FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure("moon_20s_1m"));
  TEST_ASSERT_EQUAL(1, h.settings[34]);
  TEST_ASSERT_EQUAL(5, h.settings[31]);                 // the preset overrides the shared 30 s
  TEST_ASSERT_EQUAL(60, h.settings[32]);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure("astro_30s"));
  TEST_ASSERT_EQUAL(6, h.settings[31]);
  TEST_ASSERT_EQUAL(3601, h.settings[32]);
  TEST_ASSERT_EQUAL(Op::Ok, g.configure(""));           // shared settings only
  TEST_ASSERT_EQUAL(Op::Fail, g.configure("nightlapse_30s_iso800"));
  TEST_ASSERT_EQUAL_STRING("no camera preset 'nightlapse_30s_iso800' in the profile", g.state().error);
  // a bad preset is reported with its path
  const char *bad = "{\"model\":\"x\",\"wifi\":{\"ssid\":\"a\",\"password\":\"12345678\"},\"commands\":{\"shutter_on\":\"/a\",\"shutter_off\":\"/b\"},"
                    "\"presets\":{\"m\":[{\"name\":\"s\",\"id\":31}]}}";
  Profile q; app::Messages e2;
  TEST_ASSERT_FALSE(parseProfile(bad, strlen(bad), &q, &e2));
  TEST_ASSERT_EQUAL_STRING("presets.m[0].value: missing or not a whole number", e2.msg[0]);
}

void test_start_and_stop(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  TEST_ASSERT_TRUE(h.recording);
  TEST_ASSERT_TRUE(g.state().recording);
  h.t += 8ULL * 3600 * 1000;                           // a night later
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(1, h.sleeps);
}

void test_stop_waits_out_a_30s_exposure(void) {
  // found on the HERO5 2026-11-22: after shutter off, encoding_active stays 1 until the
  // night lapse frame in progress (30 s) is written. The old fixed 15 s wait failed here.
  Profile p = prof(); FakeHero h; h.finish_ms = 32000; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(45000u, p.stop_ms);
  h.awake = true; h.recording = true; h.off_at = 0; h.finish_ms = 60000;   // a camera that never settles inside stop_s
  TEST_ASSERT_EQUAL(Op::Fail, g.stop());
  TEST_ASSERT_EQUAL_STRING("shutter off, but it is still recording", g.state().error);
}

void test_stop_when_the_ap_vanished_mid_record(void) {
  Profile p = prof(); FakeHero h; h.drop_ap_recording = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Fail, g.start());              // can't even confirm: the AP went with the shutter
  TEST_ASSERT_TRUE(h.recording);
  TEST_ASSERT_EQUAL(Op::Fail, g.stop());
  TEST_ASSERT_EQUAL_STRING("could not rejoin the camera AP to stop it", g.state().error);
}

// Dec 2 18:23: a camera still recording from an earlier run refused "shutter on"
void test_configure_ends_a_leftover_recording(void) {
  Profile p = prof(); FakeHero h; h.recording = true; h.finish_ms = 20000; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.wake());
  TEST_ASSERT_EQUAL(Op::Ok, g.configure(""));
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  TEST_ASSERT_TRUE(h.recording);
}

// Dec 2 18:19: the AP went while it recorded and the stop could not rejoin.
void test_stop_brings_the_ap_back_over_ble(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  h.drop_ap_recording = true; h.ble_ap = false;           // hours later: the AP is gone
  TEST_ASSERT_FALSE(h.joined());
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(1, h.ble_calls);
  TEST_ASSERT_EQUAL(0, h.ble_shutters);                   // stopped over Wi-Fi, verified
}

void test_stop_falls_back_to_the_ble_shutter(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; h.ble_ap_revives = false; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  h.drop_ap_recording = true; h.ble_ap = false;
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(1, h.ble_shutters);
}

void test_stop_fails_when_ble_is_gone_too(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  h.drop_ap_recording = true; h.ble_ap = false; h.ble_works = false;
  TEST_ASSERT_EQUAL(Op::Fail, g.stop());
  TEST_ASSERT_TRUE(h.recording);
}

// Dec 5 07:01: BLE brought the AP back, but the shutter-offs went unanswered for a while
void test_stop_keeps_trying_an_unanswering_camera(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  h.drop_ap_recording = true; h.ble_ap = false;
  h.http_dead_until = h.t + 15000;                         // the old 3 tries gave up inside this
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(0, h.ble_shutters);                    // stopped over Wi-Fi, verified
}

void test_stop_never_answered_uses_the_ble_shutter(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  h.http_dead_until = ~0ULL;
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_FALSE(h.recording);
  TEST_ASSERT_EQUAL(2, h.ble_calls);                       // AP-on, both rounds
  TEST_ASSERT_EQUAL(1, h.ble_shutters);
  TEST_ASSERT_TRUE(h.t < 150000);                          // inside the FSM's cam_stop_ms
  FakeHero n; GoPro g2(n, p);                              // no bond: an honest failure
  TEST_ASSERT_EQUAL(Op::Ok, g2.start());
  n.http_dead_until = ~0ULL;
  TEST_ASSERT_EQUAL(Op::Fail, g2.stop());
  TEST_ASSERT_EQUAL_STRING("shutter off not answered", g2.state().error);
  TEST_ASSERT_TRUE(n.recording);
}

void test_stop_still_recording_uses_the_ble_shutter(void) {
  Profile p = prof(); FakeHero h; h.ble_bond = true; h.finish_ms = 60000; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Ok, g.start());
  TEST_ASSERT_EQUAL(Op::Ok, g.stop());
  TEST_ASSERT_EQUAL(1, h.ble_shutters);
}

void test_cancel_stops_a_wake(void) {
  Profile p = prof(); FakeHero h; h.awake = false; h.wol_works = false; h.cancel_at = 4000; GoPro g(h, p);
  TEST_ASSERT_EQUAL(Op::Fail, g.wake());
  TEST_ASSERT_TRUE(h.t < 9000);
  TEST_ASSERT_EQUAL(0, h.rails);                       // never got as far as the rail
}

void test_discover_saves_three_files(void) {
  Profile p = prof(); FakeHero h; GoPro g(h, p);
  long n = 0;
  TEST_ASSERT_EQUAL(Op::Ok, g.discover(&n));
  TEST_ASSERT_TRUE(n > 64000);
  FakeHero a; a.awake = false; a.ap_in_sleep = false; GoPro g2(a, p);
  TEST_ASSERT_EQUAL(Op::Fail, g2.discover(&n));
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_profile_parses_and_rejects);
  RUN_TEST(test_wake_already_awake);
  RUN_TEST(test_wake_by_wol);
  RUN_TEST(test_wake_a_sleeping_hero5_that_still_answers);
  RUN_TEST(test_wake_falls_back_to_the_rail);
  RUN_TEST(test_wake_gives_up_inside_its_deadline);
  RUN_TEST(test_ble_wakes_a_camera_whose_ap_is_gone);
  RUN_TEST(test_ble_skipped_without_a_bond_or_when_disabled);
  RUN_TEST(test_ble_failure_falls_back_to_wifi);
  RUN_TEST(test_pair_does_the_three_app_steps);
  RUN_TEST(test_configure_applies_and_reads_back);
  RUN_TEST(test_presets_apply_on_top_of_the_shared_settings);
  RUN_TEST(test_start_and_stop);
  RUN_TEST(test_stop_waits_out_a_30s_exposure);
  RUN_TEST(test_stop_when_the_ap_vanished_mid_record);
  RUN_TEST(test_configure_ends_a_leftover_recording);
  RUN_TEST(test_stop_brings_the_ap_back_over_ble);
  RUN_TEST(test_stop_falls_back_to_the_ble_shutter);
  RUN_TEST(test_stop_fails_when_ble_is_gone_too);
  RUN_TEST(test_stop_keeps_trying_an_unanswering_camera);
  RUN_TEST(test_stop_never_answered_uses_the_ble_shutter);
  RUN_TEST(test_stop_still_recording_uses_the_ble_shutter);
  RUN_TEST(test_cancel_stops_a_wake);
  RUN_TEST(test_discover_saves_three_files);
  RUN_TEST(test_us_dst_rule);
  RUN_TEST(test_gp_datetime_encoding);
  RUN_TEST(test_configure_sets_the_camera_clock_to_local_time);
  RUN_TEST(test_camera_clock_follows_daylight_saving);
  RUN_TEST(test_camera_clock_trouble_never_fails_the_configure);
  RUN_TEST(test_profile_set_time_needs_a_clock_and_placeholder);
  return UNITY_END();
}
