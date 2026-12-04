#pragma once

// SD card on the shared SPI bus. Callers of SD.* hold SpiBus::Guard themselves.
namespace SdCard {
bool mount();       // (re-)mounts the card; false if none is inserted
void invalidate();  // forget the mount, next mount() starts over
void unmount();     // closes the card cleanly, e.g. before a firmware starts
}
