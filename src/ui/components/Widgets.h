#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include <functional>
#include <vector>
#include "ui/UIManager.h"

namespace Ui {
// Empty screen with room for the status bar and a flex column layout.
lv_obj_t* makeScreen();
// Header row with "<" back button and title. Returns the header row.
lv_obj_t* header(lv_obj_t* scr, const char* title, ScreenId back = ScreenId::Dashboard);
// Same, with the section's accent colour on the back button.
lv_obj_t* header(lv_obj_t* scr, const char* title, ScreenId back, lv_color_t accent);
lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user = nullptr);
String formatBytes(uint64_t bytes);
// Run cb when obj gets deleted (to clean up timers / state of a screen).
void onDelete(lv_obj_t* obj, std::function<void()> cb);
}

namespace Dialogs {
using IndexCb = std::function<void(int)>;   // -1 = cancelled
using TextCb = std::function<void(const String&)>;

void message(const String& title, const String& text);
// Buttons in a row (short labels). cb receives the button index.
void choice(const String& title, const String& text, const std::vector<String>& buttons, IndexCb cb);
// Scrollable list of entries + Cancel.
void list(const String& title, const std::vector<String>& items, IndexCb cb);
void textInput(const String& title, const String& placeholder, bool password, TextCb cb);
// Non-interactive overlay, close with Dialogs::close(handle).
lv_obj_t* busy(const String& text);
void busyText(lv_obj_t* dialog, const String& text);  // updates a busy() dialog and redraws
void close(lv_obj_t* dialog);
// Close every open dialog without invoking callbacks (screen change).
void closeAll();
}
