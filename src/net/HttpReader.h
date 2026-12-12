#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>

// Abstract byte source (SD file or HTTP stream).
struct Reader {
    virtual ~Reader() = default;
    virtual int read(uint8_t* buf, size_t len) = 0;   // <0 error, 0 EOF
    virtual uint32_t size() = 0;                      // 0 = unknown
};

struct HttpReader : Reader {
    WiFiClientSecure tls;
    WiFiClient plain;
    HTTPClient http;
    WiFiClient* stream = nullptr;
    int32_t len = -1;
    uint32_t got = 0;
    String error;
    bool open(const String& url) {
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        http.setTimeout(20000);
        bool ok;
        if (url.startsWith("https://")) {
            tls.setInsecure();  // the callers check a sha256
            ok = http.begin(tls, url);
        } else {
            ok = http.begin(plain, url);
        }
        if (!ok) { error = "Invalid URL"; return false; }
        int code = http.GET();
        if (code != HTTP_CODE_OK) { error = String("HTTP ") + code; return false; }
        len = http.getSize();
        stream = http.getStreamPtr();
        return true;
    }
    ~HttpReader() override { http.end(); }
    int read(uint8_t* buf, size_t want) override {
        if (len >= 0 && got >= static_cast<uint32_t>(len)) return 0;
        uint32_t start = millis();
        while (true) {
            size_t avail = stream->available();
            if (avail) {
                int n = stream->readBytes(buf, std::min(avail, want));
                got += n;
                return n;
            }
            if (!http.connected()) return len < 0 ? 0 : -1;
            if (millis() - start > 20000) return -1;
            delay(2);
        }
    }
    uint32_t size() override { return len > 0 ? len : 0; }
};
