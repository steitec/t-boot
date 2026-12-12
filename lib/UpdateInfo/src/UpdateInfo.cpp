#include "UpdateInfo.h"

#include <ArduinoJson.h>

namespace updateinfo {
bool parseVersion(const std::string& t, Version& out) {
    size_t pos = 0;
    int num[3];
    for (int i = 0; i < 3; ++i) {
        if (i > 0 && (pos >= t.size() || t[pos++] != '.')) return false;
        const size_t start = pos;
        num[i] = 0;
        while (pos < t.size() && t[pos] >= '0' && t[pos] <= '9' && pos - start < 6) num[i] = num[i] * 10 + (t[pos++] - '0');
        if (pos == start) return false;
    }
    if (pos < t.size() && t[pos] != '-') return false;
    out.major = num[0];
    out.minor = num[1];
    out.patch = num[2];
    out.release = pos == t.size();
    return true;
}

bool isNewer(const std::string& candidate, const std::string& running) {
    Version c, r;
    if (!parseVersion(candidate, c) || !parseVersion(running, r) || !c.release) return false;
    if (c.major != r.major) return c.major > r.major;
    if (c.minor != r.minor) return c.minor > r.minor;
    return c.patch > r.patch;
}

bool parse(const std::string& json, Info& out) {
    out = Info();
    JsonDocument doc;
    if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return false;
    Info i;
    i.layout = doc["layout"] | 0;
    i.version = doc["version"] | "";
    const long long size = doc["size"] | 0LL;
    i.sha256 = doc["sha256"] | "";
    i.url = doc["url"] | "";
    i.notes = doc["notes"] | "";
    i.signature = doc["signature"] | "";
    Version v;
    if (i.layout <= 0 || !parseVersion(i.version, v) || !v.release || size <= 0 || size > kMaxSize) return false;
    if (i.sha256.size() != 64 || i.sha256.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    if (i.url.compare(0, 8, "https://") != 0 || i.signature.empty()) return false;
    i.size = static_cast<uint32_t>(size);
    out = i;
    return true;
}

std::string signedText(const Info& i) {
    return "t-boot-update\n" + std::to_string(i.layout) + "\n" + i.version + "\n" + std::to_string(i.size) + "\n" +
           i.sha256 + "\n";
}
}  // namespace updateinfo
