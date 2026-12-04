#pragma once

// Serial commands for development (one per line):
//   shot        sends the screen and the top layer as raw pixels (see scripts/screenshot.py)
//   show <id>   opens a screen (ScreenId as number; param 0)
//   dialog      opens a sample dialog
//   theme       toggles dark/light for this session (not saved)
namespace DebugConsole {
void poll();
}
