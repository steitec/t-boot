#pragma once
#include <stdint.h>

// Keyboard light and sleep, only with the T-Keyboard firmware on the keyboard controller.
// With LilyGO's original firmware nothing is sent and T-Boot never sleeps (as before).
//
// Awake: keyboard light at Settings::kbLight. After Settings::sleepMin without input: display and
// keyboard light off. The next key, trackball movement, click or touch wakes (and does nothing else).
namespace PowerSave {
void begin();          // detects T-Keyboard, switches it to character mode, sets the light
void loop();           // call from the main loop
void applySettings();  // after Settings::kbLight / sleepMin changed
void holdAwake(bool hold);  // counted: no sleep while held (install, busy dialogs)
bool asleep();
bool tkeyboard();      // T-Keyboard firmware detected
}
