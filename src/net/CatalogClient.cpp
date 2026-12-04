#include "CatalogClient.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "app/BootManager.h"
#include "config.h"
#include "storage/LittleFSManager.h"

namespace {
std::vector<CatalogEntry> items;
volatile CatalogClient::State st = CatalogClient::State::Idle;
uint32_t fetchedAtMs = 0;  // 0 = not downloaded since boot (the list may come from the cache)
String err;
volatile uint32_t gen = 0;
String pendingJson;   // handed from the download task to the UI thread
volatile bool pending = false;

bool parse(const String& json, std::vector<CatalogEntry>& out, String& error) {
    JsonDocument doc;
    DeserializationError e = deserializeJson(doc, json);
    if (e) { error = String("JSON: ") + e.c_str(); return false; }
    JsonArray arr = doc["firmwares"].as<JsonArray>();
    if (arr.isNull()) { error = "JSON: no 'firmwares' array"; return false; }
    out.clear();
    for (JsonObject o : arr) {
        CatalogEntry c;
        c.id = o["id"] | "";
        c.name = o["name"] | "";
        c.category = o["category"] | "Other";
        c.description = o["description"] | "";
        c.version = o["version"] | "";
        c.url = o["url"] | "";
        c.sha256 = o["sha256"] | "";
        c.changelog = o["changelog"] | "";
        c.size = o["size"] | 0;
        if (!c.id.isEmpty() && !c.url.isEmpty()) out.push_back(c);
    }
    return true;
}

void downloadTask(void*) {
    String body;
    {
        WiFiClientSecure tls;
        tls.setInsecure();  // integrity of firmware images is checked via sha256
        HTTPClient http;
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setTimeout(15000);
        if (!http.begin(tls, CATALOG_URL)) {
            err = "Invalid catalog URL";
        } else {
            int code = http.GET();
            if (code == HTTP_CODE_OK) body = http.getString();
            else err = String("HTTP ") + code;
            http.end();
        }
    }
    if (body.isEmpty()) {
        if (err.isEmpty()) err = "Empty response";
        Serial.printf("[catalog] %s: %s\n", CATALOG_URL, err.c_str());
        st = CatalogClient::State::Error;
    } else {
        pendingJson = body;
        pending = true;   // parsed on the UI thread in state()
    }
    vTaskDelete(nullptr);
}

void applyPending() {
    if (!pending) return;
    pending = false;
    std::vector<CatalogEntry> parsed;
    String e;
    if (parse(pendingJson, parsed, e)) {
        items = std::move(parsed);
        gen++;
        fetchedAtMs = millis() | 1;
        if (LittleFSManager::mounted()) {
            File f = LittleFS.open(CATALOG_CACHE, "w");
            if (f) { f.print(pendingJson); f.close(); }
        }
        st = CatalogClient::State::Ready;
        BootManager::identifyFromCatalog(true);
    } else {
        err = e;
        Serial.printf("[catalog] %s\n", err.c_str());
        st = CatalogClient::State::Error;
    }
    pendingJson = String();
}
}  // namespace

namespace CatalogClient {
void loadCache() {
    if (!LittleFSManager::mounted() || !LittleFS.exists(CATALOG_CACHE)) return;
    File f = LittleFS.open(CATALOG_CACHE, "r");
    if (!f) return;
    String json = f.readString();
    f.close();
    String e;
    if (parse(json, items, e)) { gen++; st = State::Ready; }
}

void refreshAsync() {
    if (st == State::Loading) return;
    if (WiFi.status() != WL_CONNECTED) {
        err = "No WiFi connection";
        st = State::Error;
        return;
    }
    err = "";
    st = State::Loading;
    xTaskCreatePinnedToCore(downloadTask, "catalog", 12288, nullptr, 1, nullptr, 0);
}

bool fresh() {
    return fetchedAtMs != 0 && millis() - fetchedAtMs < 5 * 60 * 1000UL;
}

State state() {
    applyPending();
    return st;
}
String lastError() { return err; }
uint32_t generation() { return gen; }
const std::vector<CatalogEntry>& entries() { return items; }

std::vector<String> categories() {
    std::vector<String> out;
    for (auto& e : items) {
        bool found = false;
        for (auto& c : out) found |= c == e.category;
        if (!found) out.push_back(e.category);
    }
    return out;
}

std::vector<int> filter(const String& query, const String& category) {
    std::vector<int> out;
    String q = query;
    q.toLowerCase();
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& e = items[i];
        if (!category.isEmpty() && e.category != category) continue;
        if (!q.isEmpty()) {
            String hay = e.name + " " + e.description + " " + e.category;
            hay.toLowerCase();
            if (hay.indexOf(q) < 0) continue;
        }
        out.push_back(static_cast<int>(i));
    }
    return out;
}

const CatalogEntry* findById(const String& id) {
    for (auto& e : items)
        if (e.id == id) return &e;
    return nullptr;
}
}  // namespace CatalogClient
