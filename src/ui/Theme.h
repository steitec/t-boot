#pragma once
#include <Arduino.h>
#include <lvgl.h>

// Colours of the T-Boot UI: calm slate surfaces, flat muted accents, no gradients or shadows.
// Dark and light variants follow Settings::darkTheme.
namespace Theme {
struct Palette {
    lv_color_t bg;        // screen background
    lv_color_t bar;       // status bar
    lv_color_t surface;   // cards, tiles, lists
    lv_color_t raised;    // buttons, inputs
    lv_color_t line;      // borders and separators
    lv_color_t text;
    lv_color_t muted;     // secondary text
    lv_color_t onAccent;  // text on an accent fill
    lv_color_t teal, blue, violet, amber, sage, rose;
};

const Palette& c();

// Builds the LVGL theme for the current mode and activates it.
void apply();

lv_color_t slotColor(int slot);
lv_color_t categoryColor(const String& category);
lv_color_t ok();
lv_color_t warn();
lv_color_t error();

// Focus ring of obj in the given colour (instead of the default accent).
void focusColor(lv_obj_t* obj, lv_color_t color);
// Button filled with the accent colour (main action of a screen).
void primaryButton(lv_obj_t* btn, lv_color_t color);
}  // namespace Theme
