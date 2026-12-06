#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include <stdint.h>

// Unified input: GT911 touch (pointer), physical keyboard + trackball (keypad).
namespace Input {
void begin();
void attachLvgl(lv_group_t* group);
void setGroup(lv_group_t* group);
// True while any key / the trackball button is held (used at boot).
// `what` (optional) receives a short description of what was detected.
bool anyKeyHeld(uint32_t windowMs, String* what = nullptr);
// Increments on every user interaction (touch, key, trackball).
uint32_t activityCounter();
// Queues an LVGL key as if it came from the keyboard/trackball (serial console).
void injectKey(uint32_t key);
}
