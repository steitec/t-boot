#include "PowerSave.h"

#include <Arduino.h>
#include <TBootKbLight.h>
#include <Wire.h>

#include "Settings.h"
#include "hardware/Display.h"
#include "hardware/Input.h"

// All keyboard writes happen in the main loop task, the same task that polls the keyboard in the
// LVGL read callback, so they never interleave with a read.
namespace {
bool detected = false;
bool sleeping = false;
int holds = 0;

void writeLight() { tbootKbLightWrite(Wire, tbootKbLightDuty(Settings::kbLight)); }
}  // namespace

namespace PowerSave {
void begin() {
    detected = tbootKbDetect(Wire);
    Serial.printf("[tboot] keyboard: %s\n", detected ? "T-Keyboard firmware" : "original firmware");
    if (!detected) return;
    tbootKbKeyMode(Wire);
    tbootKbWake(Wire);  // a slot may have left it asleep
    writeLight();
}

void loop() {
    if (!detected) return;
    if (sleeping) {
        if (!Input::takeWakeInput()) return;
        sleeping = false;
        Input::setAsleep(false);
        Display::setBacklight(true);
        tbootKbWake(Wire);
        writeLight();
        Serial.println("[tboot] wake");
        return;
    }
    if (holds > 0 || !tbootSleepDue(millis(), Input::lastActivityMs(), Settings::sleepMin)) return;
    sleeping = true;
    Input::setAsleep(true);
    tbootKbSleep(Wire);
    Display::setBacklight(false);
    Serial.println("[tboot] sleep");
}

void applySettings() {
    if (detected && !sleeping) writeLight();
}

void holdAwake(bool hold) {
    if (hold) holds++;
    else if (holds > 0) holds--;
}

bool asleep() { return sleeping; }
bool tkeyboard() { return detected; }
}  // namespace PowerSave
