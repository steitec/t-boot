#pragma once
#include <Arduino.h>
#include <lvgl.h>

enum class ScreenId {
    Dashboard,
    Catalog,
    CatalogDetail,   // param: catalog entry index
    SlotManager,
    Settings,
    FileBrowser,
    Install,
    AutoBoot,        // param: slot
    Update,
};

namespace UIManager {
void begin();
void showSplash();
void splashStatus(const String& text);  // replaces the hint line on the splash
void show(ScreenId id, int param = 0);
void applyTheme();
lv_group_t* group();

// Modal focus handling: dialogs get their own keypad group so that the
// trackball/keyboard cannot navigate the screen underneath.
lv_group_t* pushModalGroup();
void popModalGroup(lv_group_t* g);
}
