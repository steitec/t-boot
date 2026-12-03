#pragma once
#include <Arduino.h>
#include <vector>

struct WifiNetwork {
    String ssid;
    int32_t rssi;
    bool secure;
};

// Connection management; credentials live in the system NVS ("tboot_wifi").
namespace WiFiManager {
void begin();                  // connects with stored credentials, if any
void loop();
bool connected();
String ssid();
String ip();
bool hasTime();
String timeString();           // "HH:MM" or ""

void startScan();
bool scanDone();
std::vector<WifiNetwork> scanResults();

void connect(const String& ssid, const String& password, bool store = true);
void forget();
}
