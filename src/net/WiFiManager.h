#pragma once
#include <Arduino.h>
#include <vector>

struct WifiNetwork {
    String ssid;
    int32_t rssi;
    bool secure;
};

// Connection management; credentials live in the system NVS ("tboot_wifi").
// The radio is on while Settings::wifiOn is set and T-Boot is not asleep. loop() follows both, so
// changing the setting is enough. A running download finishes before the radio goes off.
namespace WiFiManager {
void begin();                  // connects with stored credentials, if any (and WiFi is on)
void loop();                   // switches the radio on and off; call after PowerSave::loop()
bool connected();
String ssid();
String ip();
bool hasTime();
String timeString();           // "HH:MM" or ""

void startScan();
bool scanDone();               // also true when the scan failed (no results)
std::vector<WifiNetwork> scanResults();

void connect(const String& ssid, const String& password, bool store = true);
void forget();
}
