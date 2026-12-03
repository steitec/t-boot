#include "Settings.h"
#include <Preferences.h>
#include "config.h"

namespace Settings {
bool autoBoot = true;
uint8_t autoBootSec = DEFAULT_AUTOBOOT_S;
bool darkTheme = true;
int8_t lastSlot = -1;

void load() {
    Preferences p;
    p.begin("tboot", true);
    autoBoot = p.getBool("autoboot", true);
    autoBootSec = p.getUChar("abtime", DEFAULT_AUTOBOOT_S);
    darkTheme = p.getBool("dark", true);
    lastSlot = p.getChar("lastslot", -1);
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
    p.putChar("lastslot", lastSlot);
    p.putUChar("cfgver", 2);
    p.end();
}
}  // namespace Settings
