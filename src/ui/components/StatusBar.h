#pragma once

// Persistent status bar on the LVGL top layer: time, title, WiFi, battery.
namespace StatusBar {
constexpr int kHeight = 22;
void create();
void refreshStyle();
void update();
}
