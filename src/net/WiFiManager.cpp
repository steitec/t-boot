#include "WiFiManager.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include "app/PowerSave.h"
#include "app/Settings.h"
#include "config.h"
#include "installer/FirmwareInstaller.h"
#include "installer/SelfUpdater.h"
#include "net/CatalogClient.h"
#include "net/UpdateCheck.h"

namespace {
bool timeConfigured = false;
bool radioOn = false;
uint32_t scanStartedMs = 0;
constexpr uint32_t kScanRetryMs = 10000;

void startRadio() {
    radioOn = true;
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    Preferences p;
    p.begin("tboot_wifi", true);
    String s = p.getString("ssid", "");
    String pw = p.getString("pass", "");
    p.end();
    if (!s.isEmpty()) WiFi.begin(s.c_str(), pw.c_str());
    Serial.println("[tboot] wifi on");
}

void stopRadio() {
    radioOn = false;
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);
    Serial.println("[tboot] wifi off");
}

bool downloading() {
    return CatalogClient::state() == CatalogClient::State::Loading ||
           FirmwareInstaller::state() == FirmwareInstaller::State::Running ||
           SelfUpdater::state() == SelfUpdater::State::Running || UpdateCheck::busy();
}

void updateRadio() {
    const bool want = Settings::wifiOn && !PowerSave::asleep();
    if (want) {
        if (!radioOn) startRadio();
        return;
    }
    // Ask the driver, not radioOn: a reconnect that was already queued in the WiFi event task can
    // start the radio again after it was switched off.
    if (WiFi.getMode() != WIFI_OFF && !downloading()) stopRadio();
}
}  // namespace

namespace WiFiManager {
void begin() {
    WiFi.persistent(false);
    updateRadio();
}

void loop() {
    updateRadio();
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
    scanStartedMs = millis();
    WiFi.scanDelete();
    WiFi.scanNetworks(true, false);
}

bool scanDone() {
    const int16_t n = WiFi.scanComplete();
    if (n >= 0) return true;
    if (n == WIFI_SCAN_RUNNING) return false;
    // The driver refuses to scan while it is connecting, e.g. right after WiFi was switched on.
    if (millis() - scanStartedMs >= kScanRetryMs) return true;
    WiFi.scanNetworks(true, false);
    return false;
}

std::vector<WifiNetwork> scanResults() {
    std::vector<WifiNetwork> out;
    int n = WiFi.scanComplete();
    for (int i = 0; i < n; ++i) {
        if (WiFi.SSID(i).isEmpty()) continue;
        bool dup = false;
        for (auto& e : out) dup |= e.ssid == WiFi.SSID(i);
        if (!dup) out.push_back({WiFi.SSID(i), WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN});
    }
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
