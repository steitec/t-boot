#include "Settings.h"
#include <Preferences.h>
#include "config.h"

namespace Settings {
bool autoBoot = false;
uint8_t autoBootSec = DEFAULT_AUTOBOOT_S;
bool darkTheme = true;
int8_t lastSlot = -1;

void load() {
    Preferences p;
    p.begin("tboot", true);
    autoBoot = p.getBool("autoboot", false);
    autoBootSec = p.getUChar("abtime", DEFAULT_AUTOBOOT_S);
    darkTheme = p.getBool("dark", true);
    lastSlot = p.getChar("lastslot", -1);
    p.end();
}

void save() {
    Preferences p;
    p.begin("tboot", false);
    p.putBool("autoboot", autoBoot);
    p.putUChar("abtime", autoBootSec);
    p.putBool("dark", darkTheme);
    p.putChar("lastslot", lastSlot);
    p.end();
}
}  // namespace Settings
