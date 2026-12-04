#include "SdCard.h"
#include <SD.h>
#include "config.h"
#include "hardware/Display.h"

namespace {
bool ready = false;
}

namespace SdCard {
bool mount() {
    SpiBus::Guard g;
    // SD.cardType() keeps reporting a card after it was pulled, so mount afresh
    // every time; the callers (file browser, vault) are not in a hot path.
    SD.end();
    ready = SD.begin(PIN_SD_CS, Display::spi(), SD_SPI_HZ);
    return ready;
}

void invalidate() { ready = false; }

void unmount() {
    SpiBus::Guard g;
    SD.end();
    ready = false;
}
}  // namespace SdCard
