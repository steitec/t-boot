#pragma once
// Decision logic for the shared "spiffs" partition (see SpiffsVault).
//
// The partition always belongs to one slot (the owner). Before another slot is
// started, the owner's data is saved to the SD card and the target's backup is
// written back. This header holds only the rules, without hardware access, so
// it can be tested on the host (pio test -e native).
#include <cstdint>
#include <string>

namespace vault {
constexpr int kNone = -1;

struct State {
    bool known = false;        // false: state file not readable (storage not mounted)
    int owner = kNone;         // slot whose data is in the spiffs partition
    int lastLaunched = kNone;  // slot launched since the last successful backup, else kNone
    uint8_t backupMask = 0;    // bit n: /tboot/spiffs/slot<n>.bin exists and is valid
};

// The owner ran since its last backup, so the partition holds unsaved data.
bool dirty(const State& s);
bool needsBootBackup(const State& s);

struct LaunchPlan {
    bool refuse = false;       // needs the SD card, but none is present
    bool backupOwner = false;  // save partition -> slot<owner>.bin first
    bool restore = false;      // write slot<target>.bin -> partition
    bool erase = false;        // erase partition (target has no backup)
};

LaunchPlan planLaunch(const State& s, int target, bool sdPresent);

// Initial state when no state file exists yet: data already in the partition
// (not blank) is credited to the slot that ran last, so it is not erased.
State adopt(int lastSlot, bool partitionBlank);

// State after a successful action.
State afterBackup(State s);
State afterSwitch(State s, int target);
State afterSameSlotLaunch(State s, int target);
State afterWipe(State s, int slot);

// Text form for the state file: "owner lastLaunched mask", e.g. "0 0 1".
std::string serialize(const State& s);
State parse(const std::string& text);
}  // namespace vault
