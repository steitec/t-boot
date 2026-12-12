#pragma once
#include <stdint.h>
#include <string>

// The description of the newest T-Boot (update.json, written by scripts/sign_update.py).
namespace updateinfo {
constexpr int kLayout = 2;                  // partition layout this T-Boot runs on
constexpr uint32_t kMaxSize = 0x180000;     // size of a T-Boot place

struct Info {
    int layout = 0;
    std::string version;    // "0.3.1"
    uint32_t size = 0;
    std::string sha256;     // 64 lower case hex digits
    std::string url;
    std::string notes;      // not signed, only shown
    std::string signature;  // base64, ECDSA P-256 over signedText()
};

struct Version {
    int major = 0, minor = 0, patch = 0;
    bool release = false;   // false for builds between releases (0.3.0-2-gabc1234, 0.3.0-dirty)
};

// false if the answer is not a complete, plausible description (e.g. the login page of a hotel WiFi).
bool parse(const std::string& json, Info& out);
bool parseVersion(const std::string& text, Version& out);
// Only releases are offered. A build after 0.3.0 counts as 0.3.0.
bool isNewer(const std::string& candidate, const std::string& running);
// Must match signed_text() in scripts/sign_update.py.
std::string signedText(const Info& info);
}  // namespace updateinfo
