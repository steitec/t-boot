#pragma once

// SD card on the shared SPI bus. Callers of SD.* hold SpiBus::Guard themselves.
namespace SdCard {
bool mount();       // mounts on first use, re-mounts if the card was swapped
void invalidate();  // forget the mount, next mount() starts over
}
