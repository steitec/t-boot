#pragma once
#include <Arduino.h>

// Writes a firmware image (from SD card or HTTP(S)) into an OTA slot. If
// anything fails after writing has started, the slot is left empty.
// Accepts plain app images and "merged" images (bootloader + partition table +
// app at 0x10000) - for the latter only the app is written.
namespace FirmwareInstaller {
enum class Source { SdCard, Http };
enum class State { Idle, Running, Done, Error };

struct Job {
    Source source = Source::SdCard;
    String location;       // SD path or URL
    int slot = 0;
    String name;           // display name stored with the slot
    String version;
    String catalogId;
    String sha256;         // expected hex digest of the whole file (optional)
};

bool start(const Job& job);   // false if an install is already running
State state();
uint32_t bytesDone();
uint32_t bytesTotal();        // 0 if unknown
String message();
int slot();
void reset();                 // back to Idle after Done/Error
}
