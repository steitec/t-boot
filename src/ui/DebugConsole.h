#pragma once

// Serial commands for development (one per line):
//   shot        sends the screen and the top layer as raw pixels (see scripts/screenshot.py)
//   show <id> [param]  opens a screen (ScreenId as number, param e.g. catalog index)
//   dialog      opens a sample dialog
//   refresh     reloads the online catalog
//   splash      shows the boot screen (back with show 0)
//   theme       toggles dark/light for this session (not saved)
//   next [n] / prev [n] / enter / esc   key presses as from the trackball (focus, click, back)
namespace DebugConsole {
void poll();
}
