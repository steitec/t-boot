#include "WiFiManager.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include "config.h"

namespace {
bool timeConfigured = false;
bool scanning = false;
}

namespace WiFiManager {
void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    Preferences p;
    p.begin("tboot_wifi", true);
    String s = p.getString("ssid", "");
    String pw = p.getString("pass", "");
    p.end();
    if (!s.isEmpty()) WiFi.begin(s.c_str(), pw.c_str());
}

void loop() {
    if (!timeConfigured && WiFi.status() == WL_CONNECTED) {
        configTzTime(TZ_INFO, NTP_SERVER);
        timeConfigured = true;
    }
}

bool connected() { return WiFi.status() == WL_CONNECTED; }
String ssid() { return WiFi.SSID(); }
String ip() { return WiFi.localIP().toString(); }

bool hasTime() { return time(nullptr) > 1700000000; }

String timeString() {
    if (!hasTime()) return "";
    struct tm t;
    if (!getLocalTime(&t, 0)) return "";
    char buf[8];
    strftime(buf, sizeof(buf), "%H:%M", &t);
    return buf;
}

void startScan() {
    scanning = true;
    WiFi.scanDelete();
    WiFi.scanNetworks(true, false);
}

bool scanDone() { return WiFi.scanComplete() >= 0; }

std::vector<WifiNetwork> scanResults() {
    std::vector<WifiNetwork> out;
    int n = WiFi.scanComplete();
    for (int i = 0; i < n; ++i) {
        if (WiFi.SSID(i).isEmpty()) continue;
        bool dup = false;
        for (auto& e : out) dup |= e.ssid == WiFi.SSID(i);
        if (!dup) out.push_back({WiFi.SSID(i), WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
    }
    scanning = false;
    return out;
}

void connect(const String& s, const String& pw, bool store) {
    if (store) {
        Preferences p;
        p.begin("tboot_wifi", false);
        p.putString("ssid", s);
        p.putString("pass", pw);
        p.end();
    }
    WiFi.disconnect();
    WiFi.begin(s.c_str(), pw.c_str());
}

void forget() {
    Preferences p;
    p.begin("tboot_wifi", false);
    p.clear();
    p.end();
    WiFi.disconnect();
}
}  // namespace WiFiManager
