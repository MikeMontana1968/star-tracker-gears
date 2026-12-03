// =====================================================================
//  EspBle -- Bluetooth LE wake for a GoPro HERO5/6 (2026-12-01).
//
//  An idle HERO5 drops its Wi-Fi AP and never brings it back by itself
//  (Dec 1: 19 joins, NO_AP_FOUND, with the camera on wall power), and a
//  powered-off one ignores the USB rail. It still listens on BLE: the GoPro
//  App's command 03 17 01 01 on GP-0072 switches the AP on and boots a
//  camera that is off (bench-tested with firmware/ble_cam_test).
//
//    pairBegin()  camera in Connect > Connect New Device > GoPro App: forget old
//                 bonds, bond with the strongest GoPro advertising; the link stays
//                 up until pairEnd() (GoPro::pair joins Wi-Fi + pair/complete)
//    apOn()       reconnect to the bonded camera (encrypted), write AP on, wait
//                 for its 02 17 00 acknowledgement
//    bonded()     a bond is stored (NimBLE keeps it in NVS, across re-flashes)
//
//  Runs on the camera task (core 0); every call has its own timeouts.
// =====================================================================
#pragma once
#include <stddef.h>

namespace esp {
namespace ble {

bool bonded();
bool apOn(char *err, size_t n);
bool shutter(bool on, char *err, size_t n);   // 03 01 01 0x, ack 02 01 00
bool pairBegin(char *err, size_t n);
void pairEnd();

}  // namespace ble
}  // namespace esp
