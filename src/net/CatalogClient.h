#pragma once
#include <Arduino.h>
#include <vector>

struct CatalogEntry {
    String id;
    String name;
    String category;     // e.g. Meshtastic, Tools, Games, Experimental
    String description;
    String version;
    String url;          // .bin download (app image or merged image)
    String sha256;       // hex, optional but strongly recommended
    String changelog;
    uint32_t size = 0;
};

// Loads the public JSON catalog (see docs/catalog.example.json), caches it on
// LittleFS and offers search/filter.
namespace CatalogClient {
enum class State { Idle, Loading, Ready, Error };

void loadCache();             // load the cached catalog (instant, offline)
void refreshAsync();          // download in background task
bool fresh();                 // downloaded in this session within the last 5 minutes
State state();
String lastError();
uint32_t generation();        // increments whenever entries change

const std::vector<CatalogEntry>& entries();
std::vector<String> categories();
std::vector<int> filter(const String& query, const String& category);
const CatalogEntry* findById(const String& id);
}
