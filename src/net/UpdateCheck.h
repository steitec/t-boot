#pragma once
#include <Arduino.h>
#include <UpdateInfo.h>

// Looks for a new T-Boot in the background: once per start when WiFi is connected, and on request.
// A found update is kept on the storage partition, because with auto-boot T-Boot often runs only for
// a few seconds; it is checked again (signature, version) when it is loaded.
namespace UpdateCheck {
enum class State { Idle, Checking, Done, Failed };

void begin();            // loads a known update, notices the outcome of the last installation
void loop();
bool start(bool manual); // false without WiFi, while checking or on an old partition layout
bool busy();             // a check is running
State state();
String error();          // after Failed

// A newer, correctly signed T-Boot. One that failed to start is only offered after a manual check.
bool available();
const updateinfo::Info& info();
bool needsUsb();         // it is newer but needs another partition layout: web flasher

// Outcome of an installation, once after the restart: version that was installed / that failed, or "".
String installed();
String failed();
void clearOutcome();
void noteTrial(const String& version);  // before the restart into an update
}  // namespace UpdateCheck
