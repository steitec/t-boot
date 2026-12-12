#include "UpdateCheck.h"

#include <LittleFS.h>
#include <Preferences.h>

#include "app/SelfState.h"
#include "app/Settings.h"
#include "config.h"
#include "net/HttpReader.h"
#include "net/UpdateSignature.h"
#include "net/WiFiManager.h"
#include "storage/LittleFSManager.h"

namespace {
using UpdateCheck::State;

constexpr size_t kMaxAnswer = 16384;

volatile State st = State::Idle;
volatile bool arrived = false;  // the task has finished, loop() takes over its result
String answer, taskError;       // written by the task, read after `arrived`
String err;
updateinfo::Info current;
bool have = false, manualCheck = false, checkedThisStart = false;
String bad, okVersion, failedVersion;

String readPref(const char* key) {
    Preferences p;
    p.begin("tboot", true);
    const String v = p.isKey(key) ? p.getString(key, "") : String();
    p.end();
    return v;
}
void writePref(const char* key, const String& v) {
    Preferences p;
    p.begin("tboot", false);
    if (v.isEmpty()) {
        if (p.isKey(key)) p.remove(key);
    } else {
        p.putString(key, v);
    }
    p.end();
}

void forget() {
    have = false;
    if (LittleFSManager::mounted() && LittleFS.exists(UPDATE_CACHE)) LittleFS.remove(UPDATE_CACHE);
}

// "" = fine, `have` then tells whether it is newer than the running version.
String take(const String& json) {
    updateinfo::Info i;
    if (!updateinfo::parse(json.c_str(), i)) return "Unexpected answer";
    if (!updateSignatureValid(i)) return "Signature invalid";
    have = updateinfo::isNewer(i.version, TBOOT_VERSION);
    current = i;
    return "";
}

void task(void*) {
    {
        HttpReader r;
        if (r.open(TBOOT_UPDATE_URL)) {
            std::unique_ptr<char[]> buf(new (std::nothrow) char[kMaxAnswer + 1]);
            size_t n = 0;
            int got = buf ? 1 : -1;
            while (got > 0 && n <= kMaxAnswer) {
                got = r.read(reinterpret_cast<uint8_t*>(buf.get()) + n, kMaxAnswer + 1 - n);
                if (got > 0) n += got;
            }
            if (got < 0) taskError = "Connection lost";
            else if (n == 0 || n > kMaxAnswer) taskError = "Unexpected answer";
            else answer.concat(buf.get(), n);
        } else {
            taskError = r.error;
        }
    }
    arrived = true;
    vTaskDelete(nullptr);
}
}  // namespace

namespace UpdateCheck {
void begin() {
    if (!SelfState::layoutOk()) return;
    bad = readPref("updbad");
    const String tried = readPref("updtry");
    if (!tried.isEmpty()) {
        if (tried == TBOOT_VERSION) {
            okVersion = tried;
            bad = "";
        } else {
            failedVersion = bad = tried;
        }
        writePref("updbad", bad);
        writePref("updtry", "");
        Serial.printf("[update] %s: %s\n", tried.c_str(), okVersion.isEmpty() ? "did not start" : "installed");
    }
    if (LittleFSManager::mounted() && LittleFS.exists(UPDATE_CACHE)) {
        File f = LittleFS.open(UPDATE_CACHE, "r");
        const String json = f ? f.readString() : String();
        f.close();
        if (!take(json).isEmpty() || !have) forget();
    }
}

void loop() {
    if (arrived) {
        arrived = false;
        err = taskError.isEmpty() ? take(answer) : taskError;
        if (err.isEmpty()) {
            if (have && LittleFSManager::mounted()) {
                File f = LittleFS.open(UPDATE_CACHE, "w");
                if (f) f.print(answer);
            } else {
                forget();
            }
            Serial.printf("[update] newest %s, running %s%s\n", current.version.c_str(), TBOOT_VERSION,
                          available() ? ": update available" : "");
        } else {
            Serial.printf("[update] check failed: %s\n", err.c_str());
        }
        answer = String();
        st = err.isEmpty() ? State::Done : State::Failed;
    }
    if (!checkedThisStart && Settings::updateCheck && WiFiManager::connected()) {
        checkedThisStart = true;
        start(false);
    }
}

bool start(bool manual) {
    if (st == State::Checking) {
        manualCheck |= manual;  // the running check answers the request
        return manual;
    }
    if (!SelfState::layoutOk() || !WiFiManager::connected()) return false;
    checkedThisStart = true;
    manualCheck = manual;
    answer = taskError = err = "";
    st = State::Checking;
    if (xTaskCreatePinnedToCore(task, "update", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        err = "Not enough memory";
        st = State::Failed;
    }
    return true;
}

bool busy() { return st == State::Checking; }
State state() { return st; }
String error() { return err; }
bool available() { return have && (manualCheck || bad != current.version.c_str()); }
const updateinfo::Info& info() { return current; }
bool needsUsb() { return current.layout != updateinfo::kLayout; }
String installed() { return okVersion; }
String failed() { return failedVersion; }
void clearOutcome() { okVersion = failedVersion = ""; }
void noteTrial(const String& version) { writePref("updtry", version); }
}  // namespace UpdateCheck
