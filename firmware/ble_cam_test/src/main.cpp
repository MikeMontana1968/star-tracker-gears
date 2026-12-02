// =====================================================================
//  ble_cam_test -- can the ESP32 keep a GoPro HERO5/6 reachable over BLE?
//
//  The camera drops its Wi-Fi AP after a long idle; the GoPro App turns it
//  back on over Bluetooth. This sketch tries the same thing, one serial
//  command at a time (115200, newline-terminated):
//
//    scan      list BLE devices advertising the GoPro service (0xFEA6)
//    pair      camera in Connect > Connect New Device > GoPro App first:
//              bond over BLE, join the camera's Wi-Fi (password from the
//              tracker's /camera_profile.json, never printed), send
//              /gp/gpControl/command/wireless/pair/complete -- the three
//              steps the app does
//    on / off  reconnect with the stored bond, write AP on/off (03 17 01 xx)
//    join      try to join the camera's Wi-Fi and read its status (no BLE)
//    bonds     list stored bonds      forget   delete all bonds
//
//  Stand-alone; the tracker firmware is re-flashed afterwards. LittleFS is
//  mounted WITHOUT format-on-fail so the tracker's files are never touched.
// =====================================================================
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NimBLEDevice.h>
#include <WiFi.h>

static const int PIN_EN = 27;                       // TMC2209 enable, active LOW: keep the motor off
static const NimBLEUUID GP_SVC((uint16_t)0xFEA6);
static const char *GP_CMD = "b5f90072-aa8d-11e3-9046-0002a5d5c51b";
static const char *GP_RSP = "b5f90073-aa8d-11e3-9046-0002a5d5c51b";
static const char *GP_SSID = "b5f90002-aa8d-11e3-9046-0002a5d5c51b";

static String camSsid, camPass;
static NimBLEAddress camAddr;
static bool haveAddr = false;

static bool loadProfile() {
  File f = LittleFS.open("/camera_profile.json", "r");
  if (!f) { Serial.println("profile: /camera_profile.json missing"); return false; }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, f);
  f.close();
  if (e) { Serial.printf("profile: %s\n", e.c_str()); return false; }
  camSsid = (const char *)(d["wifi"]["ssid"] | "");
  camPass = (const char *)(d["wifi"]["password"] | "");
  Serial.printf("profile: ssid '%s', password %u chars\n", camSsid.c_str(), (unsigned)camPass.length());
  return camSsid.length() && camPass.length() >= 8;
}

static bool scanFor(uint32_t secs, bool list) {
  NimBLEScan *s = NimBLEDevice::getScan();
  s->setActiveScan(true);
  NimBLEScanResults r = s->start(secs, false);
  bool found = false;
  for (int i = 0; i < r.getCount(); i++) {
    NimBLEAdvertisedDevice d = r.getDevice(i);
    if (!d.isAdvertisingService(GP_SVC)) continue;
    if (list) Serial.printf("  GoPro %s (type %d) rssi %d name '%s'\n", d.getAddress().toString().c_str(),
                            d.getAddress().getType(), d.getRSSI(), d.getName().c_str());
    if (!found || d.getRSSI() > -200) { camAddr = d.getAddress(); found = true; }
  }
  s->clearResults();
  if (found) haveAddr = true;
  if (!found && list) Serial.println("  no GoPro advertising");
  return found;
}

static void onRsp(NimBLERemoteCharacteristic *, uint8_t *data, size_t len, bool) {
  Serial.print("  camera rsp:");
  for (size_t i = 0; i < len; i++) Serial.printf(" %02x", data[i]);
  Serial.println();
}

// Connect; encrypt (pairing in the camera's pairing window, the stored bond otherwise).
static NimBLEClient *connectCam() {
  if (!haveAddr && !scanFor(8, false)) { Serial.println("  camera not found in scan"); return nullptr; }
  NimBLEClient *c = NimBLEDevice::createClient();
  c->setConnectTimeout(10);
  uint32_t t0 = millis();
  if (!c->connect(camAddr)) {
    Serial.println("  connect failed, rescanning");
    if (!scanFor(8, false) || !c->connect(camAddr)) { NimBLEDevice::deleteClient(c); Serial.println("  connect failed"); return nullptr; }
  }
  Serial.printf("  connected in %lu ms\n", (unsigned long)(millis() - t0));
  if (!c->secureConnection()) {
    Serial.println("  encryption/pairing FAILED");
    c->disconnect(); NimBLEDevice::deleteClient(c); return nullptr;
  }
  Serial.printf("  encrypted, bonded=%d\n", c->getConnInfo().isBonded());
  return c;
}

static bool joinCamWifi(uint32_t ms) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(camSsid.c_str(), camPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < ms) delay(200);
  bool ok = WiFi.status() == WL_CONNECTED;
  Serial.printf("  wifi join %s in %lu ms\n", ok ? "OK" : "FAILED", (unsigned long)(millis() - t0));
  return ok;
}

static int httpGet(const char *path, String *body) {
  HTTPClient h;
  h.setTimeout(4000);
  h.begin(String("http://10.5.5.9") + path);
  int code = h.GET();
  if (body) *body = code > 0 ? h.getString() : String();
  h.end();
  return code;
}

static void wifiOff() { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }

static void cmdPair() {
  if (!loadProfile()) return;
  NimBLEClient *c = connectCam();
  if (!c) return;
  NimBLERemoteService *s = c->getService("b5f90001-aa8d-11e3-9046-0002a5d5c51b");
  if (s) {
    NimBLERemoteCharacteristic *ch = s->getCharacteristic(GP_SSID);
    if (ch) Serial.printf("  camera ssid over BLE: '%s'\n", ch->readValue().c_str());
  }
  if (joinCamWifi(20000)) {
    String b;
    int code = httpGet("/gp/gpControl/command/wireless/pair/complete?success=1&deviceName=StarTracker", &b);
    Serial.printf("  pair/complete -> %d %s\n", code, b.c_str());
  }
  wifiOff();
  Serial.printf("  ble still connected: %d\n", c->isConnected());
  c->disconnect();
  NimBLEDevice::deleteClient(c);
  Serial.println("pair: done -- check the camera screen");
}

static void cmdAp(bool on) {
  uint32_t t0 = millis();
  NimBLEClient *c = connectCam();
  if (!c) return;
  NimBLERemoteService *s = c->getService(GP_SVC);
  NimBLERemoteCharacteristic *cmd = s ? s->getCharacteristic(GP_CMD) : nullptr;
  NimBLERemoteCharacteristic *rsp = s ? s->getCharacteristic(GP_RSP) : nullptr;
  if (!cmd) { Serial.println("  no command characteristic"); c->disconnect(); NimBLEDevice::deleteClient(c); return; }
  if (rsp && rsp->canNotify()) rsp->subscribe(true, onRsp);
  uint8_t p[4] = {0x03, 0x17, 0x01, (uint8_t)(on ? 1 : 0)};
  bool ok = cmd->writeValue(p, sizeof p, true);
  Serial.printf("  AP %s write %s\n", on ? "ON" : "OFF", ok ? "OK" : "FAILED");
  delay(1500);
  c->disconnect();
  NimBLEDevice::deleteClient(c);
  Serial.printf("ap %s: done in %lu ms\n", on ? "on" : "off", (unsigned long)(millis() - t0));
}

static void cmdJoin() {
  if (!loadProfile()) return;
  if (joinCamWifi(20000)) {
    String b;
    int code = httpGet("/gp/gpControl/status", &b);
    Serial.printf("  status -> %d (%u bytes)\n", code, (unsigned)b.length());
  }
  wifiOff();
}

static void cmdBonds() {
  int n = NimBLEDevice::getNumBonds();
  Serial.printf("bonds: %d\n", n);
  for (int i = 0; i < n; i++) Serial.printf("  %s\n", NimBLEDevice::getBondedAddress(i).toString().c_str());
}

void setup() {
  pinMode(PIN_EN, OUTPUT);
  digitalWrite(PIN_EN, HIGH);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== ble_cam_test ===");
  if (!LittleFS.begin(false)) Serial.println("LittleFS: mount failed (NOT formatting)");
  NimBLEDevice::init("StarTracker");
  NimBLEDevice::setSecurityAuth(true, false, true);          // bond, no MITM, SC if offered
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);  // "just works"
  cmdBonds();
  Serial.println("commands: scan pair on off join bonds forget");
}

void loop() {
  if (!Serial.available()) { delay(20); return; }
  String l = Serial.readStringUntil('\n');
  l.trim();
  if (!l.length()) return;
  Serial.printf("> %s\n", l.c_str());
  if (l == "scan") scanFor(8, true);
  else if (l == "pair") cmdPair();
  else if (l == "on") cmdAp(true);
  else if (l == "off") cmdAp(false);
  else if (l == "join") cmdJoin();
  else if (l == "bonds") cmdBonds();
  else if (l == "forget") { NimBLEDevice::deleteAllBonds(); Serial.println("bonds deleted"); }
  else Serial.println("? scan pair on off join bonds forget");
  Serial.println("ready");
}
