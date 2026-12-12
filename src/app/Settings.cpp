#include "Settings.h"
#include <Preferences.h>
#include "config.h"
#include <TBootKeyboard.h>

namespace Settings {
bool autoBoot = true;
uint8_t autoBootSec = DEFAULT_AUTOBOOT_S;
bool darkTheme = true;
bool wifiOn = true;
bool updateCheck = true;
int8_t lastSlot = -1;
uint8_t kbLight = TBOOT_KB_LEVEL_DEFAULT;
uint8_t sleepMin = TBOOT_SLEEP_DEFAULT_MIN;

void load() {
    Preferences p;
    p.begin("tboot", true);
    autoBoot = p.getBool("autoboot", true);
    autoBootSec = p.getUChar("abtime", DEFAULT_AUTOBOOT_S);
    darkTheme = p.getBool("dark", true);
    wifiOn = p.getBool("wifi", true);
    updateCheck = p.getBool("updchk", true);
    lastSlot = p.getChar("lastslot", -1);
    kbLight = tbootSanitizeKbLevel(p.getUChar("kblight", TBOOT_KB_LEVEL_DEFAULT));
    sleepMin = tbootSanitizeSleepMinutes(p.getUChar("sleep", TBOOT_SLEEP_DEFAULT_MIN));
    const uint8_t version = p.getUChar("cfgver", 1);
    p.end();
    // Settings version 1 stored the old default (auto-boot off) on every slot
    // start, without the user ever choosing it. Version 2 switches to the new
    // default once.
    if (version < 2) {
        autoBoot = true;
        save();
    }
}

void save() {
    Preferences p;
    p.begin("tboot", false);
    p.putBool("autoboot", autoBoot);
    p.putUChar("abtime", autoBootSec);
    p.putBool("dark", darkTheme);
    p.putBool("wifi", wifiOn);
    p.putBool("updchk", updateCheck);
    p.putChar("lastslot", lastSlot);
    p.putUChar("kblight", kbLight);
    p.putUChar("sleep", sleepMin);
    p.putUChar("cfgver", 2);
    p.end();
}
}  // namespace Settings
