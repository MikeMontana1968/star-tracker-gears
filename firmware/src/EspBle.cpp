#include "EspBle.h"
#include <Arduino.h>
#include <NimBLEDevice.h>

namespace esp {
namespace ble {

static const NimBLEUUID GP_SVC((uint16_t)0xFEA6);
static const char *GP_CMD = "b5f90072-aa8d-11e3-9046-0002a5d5c51b";
static const char *GP_RSP = "b5f90073-aa8d-11e3-9046-0002a5d5c51b";

static bool s_init = false;
static NimBLEClient *s_pair = nullptr;          // held open between pairBegin and pairEnd
static volatile bool s_ack = false;

static void init() {
  if (s_init) return;
  NimBLEDevice::init("StarTracker");
  NimBLEDevice::setSecurityAuth(true, false, true);           // bond, no MITM, SC if offered
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);   // "just works", as the app
  s_init = true;
}

bool bonded() {
  init();
  return NimBLEDevice::getNumBonds() > 0;
}

// Scan for GoPros. want != null: only that address. Else the strongest one.
static bool scan(uint32_t secs, const NimBLEAddress *want, NimBLEAddress *out) {
  NimBLEScan *s = NimBLEDevice::getScan();
  s->setActiveScan(true);
  NimBLEScanResults r = s->start(secs, false);
  int best = -1000;
  bool found = false;
  for (int i = 0; i < r.getCount(); i++) {
    NimBLEAdvertisedDevice d = r.getDevice(i);
    if (!d.isAdvertisingService(GP_SVC)) continue;
    if (want && !(d.getAddress() == *want)) continue;
    if (d.getRSSI() > best) { best = d.getRSSI(); *out = d.getAddress(); found = true; }
  }
  s->clearResults();
  return found;
}

static void drop(NimBLEClient *c) {
  if (!c) return;
  if (c->isConnected()) c->disconnect();
  NimBLEDevice::deleteClient(c);
}

// connect + encrypt; nullptr with *err filled on failure
static NimBLEClient *open(const NimBLEAddress &a, char *err, size_t n) {
  NimBLEClient *c = NimBLEDevice::createClient();
  c->setConnectTimeout(6);
  if (!c->connect(a)) {
    // the first connect often fails (status 574) until a scan has seen it advertise
    NimBLEAddress seen;
    if (!scan(6, &a, &seen) || !c->connect(seen)) {
      snprintf(err, n, "camera not reachable over BLE");
      drop(c);
      return nullptr;
    }
  }
  if (!c->secureConnection()) {
    snprintf(err, n, "BLE encryption failed (re-pair?)");
    drop(c);
    return nullptr;
  }
  return c;
}

static volatile uint8_t s_want = 0;

static void onRsp(NimBLERemoteCharacteristic *, uint8_t *d, size_t len, bool) {
  // 02 <id> 00 = the command id, status 0 (ok): 0x17 AP control, 0x01 shutter
  if (len >= 3 && d[1] == s_want && d[2] == 0x00) s_ack = true;
}

static bool sendOnce(const NimBLEAddress &a, const uint8_t *p, size_t len, const char *what,
                     uint32_t t0, char *err, size_t n);

// One GoPro command over BLE: p = {len, id, params...}; the ack is {2, id, 0}.
// Dec 2 06:42: the first link to a camera idle all night dropped during
// encryption (rc=7) and the next two never connected (574). So: several
// tries, a pause between, within a budget.
static bool send(const uint8_t *p, size_t len, const char *what, char *err, size_t n) {
  init();
  if (NimBLEDevice::getNumBonds() == 0) { snprintf(err, n, "not paired (cam_pair)"); return false; }
  NimBLEAddress a = NimBLEDevice::getBondedAddress(0);
  uint32_t t0 = millis();
  for (int i = 1; i <= 4; i++) {
    if (sendOnce(a, p, len, what, t0, err, n)) return true;
    Serial.printf("ble: %s try %d failed: %s\n", what, i, err);
    if (millis() - t0 > 30000) break;
    delay(3000);                                 // let a waking camera bring its radio up
  }
  return false;
}

bool apOn(char *err, size_t n) {
  static const uint8_t p[4] = {0x03, 0x17, 0x01, 0x01};
  return send(p, sizeof p, "camera AP on", err, n);
}

bool shutter(bool on, char *err, size_t n) {
  const uint8_t p[4] = {0x03, 0x01, 0x01, (uint8_t)(on ? 1 : 0)};
  return send(p, sizeof p, on ? "shutter on" : "shutter off", err, n);
}

static bool sendOnce(const NimBLEAddress &a, const uint8_t *p, size_t len, const char *what,
                     uint32_t t0, char *err, size_t n) {
  NimBLEClient *c = open(a, err, n);
  if (!c) return false;
  NimBLERemoteService *s = c->getService(GP_SVC);
  if (!s) { delay(500); s = c->getService(GP_SVC); }          // one retry: discovery can time out
  NimBLERemoteCharacteristic *cmd = s ? s->getCharacteristic(GP_CMD) : nullptr;
  NimBLERemoteCharacteristic *rsp = s ? s->getCharacteristic(GP_RSP) : nullptr;
  if (!cmd) {
    snprintf(err, n, s ? "no GoPro command characteristic" : "GoPro service not found");
    Serial.printf("ble: %s (connected=%d)\n", err, c->isConnected());
    drop(c); return false;
  }
  s_ack = false;
  s_want = p[1];
  if (rsp && rsp->canNotify()) rsp->subscribe(true, onRsp);
  bool ok = cmd->writeValue(p, len, true);
  uint32_t until = millis() + 3000;
  while (ok && !s_ack && millis() < until) delay(50);
  drop(c);
  if (!ok) { snprintf(err, n, "%s: write failed", what); return false; }
  Serial.printf("ble: %s (%s) in %lu ms\n", what, s_ack ? "acknowledged" : "no ack", (unsigned long)(millis() - t0));
  return true;                                   // the write went through: count it
}

bool pairBegin(char *err, size_t n) {
  init();
  pairEnd();
  uint32_t until = millis() + 60000;             // the camera's pairing window is ~3 min
  while (millis() < until) {
    NimBLEAddress a;
    if (!scan(5, nullptr, &a)) continue;
    NimBLEDevice::deleteBond(a);                 // a stale bond would be reused, not renewed
    NimBLEClient *c = NimBLEDevice::createClient();
    c->setConnectTimeout(6);
    if (!c->connect(a)) { drop(c); continue; }
    if (!c->secureConnection()) { drop(c); delay(1000); continue; }   // not in pairing mode yet
    // keep only this bond: apOn() reconnects to bond 0
    for (int i = NimBLEDevice::getNumBonds() - 1; i >= 0; i--) {
      NimBLEAddress b = NimBLEDevice::getBondedAddress(i);
      if (!(b == a)) NimBLEDevice::deleteBond(b);
    }
    Serial.printf("ble: bonded with %s\n", a.toString().c_str());
    s_pair = c;
    return true;
  }
  snprintf(err, n, "no GoPro accepted pairing in 60 s (GoPro App pairing screen?)");
  return false;
}

void pairEnd() {
  drop(s_pair);
  s_pair = nullptr;
}

}  // namespace ble
}  // namespace esp
