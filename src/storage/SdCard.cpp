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
    if (ready && SD.cardType() != CARD_NONE) return true;
    SD.end();
    ready = SD.begin(PIN_SD_CS, Display::spi(), 10000000);
    return ready;
}

void invalidate() { ready = false; }
}  // namespace SdCard
