#include "SpiffsVaultPlan.h"
#include <cstdio>

namespace vault {
namespace {
bool hasBackup(const State& s, int slot) { return slot >= 0 && slot < 8 && (s.backupMask & (1u << slot)); }
}  // namespace

bool dirty(const State& s) { return s.known && s.owner != kNone && s.lastLaunched == s.owner; }

bool needsBootBackup(const State& s) { return dirty(s); }

LaunchPlan planLaunch(const State& s, int target, bool sdPresent) {
    LaunchPlan p;
    if (!s.known || s.owner == target) return p;
    p.backupOwner = dirty(s);
    p.restore = hasBackup(s, target);
    p.erase = !p.restore;
    if ((p.backupOwner || p.restore) && !sdPresent) {
        p = LaunchPlan{};
        p.refuse = true;
    }
    return p;
}

State adopt(int lastSlot, int activeSlot, int slotCount, bool partitionHasData, uint8_t sdBackups) {
    State s;
    s.known = true;
    s.backupMask = sdBackups;
    if (!partitionHasData) return s;
    auto valid = [slotCount](int slot) { return slot >= 0 && slot < slotCount; };
    s.owner = valid(lastSlot) ? lastSlot : valid(activeSlot) ? activeSlot : kOrphan;
    s.lastLaunched = s.owner;  // unsaved: back it up before anything else
    return s;
}

State beforeDestructive(State s) {
    s.owner = kNone;
    s.lastLaunched = kNone;
    return s;
}

State afterBackup(State s) {
    if (s.owner >= 0 && s.owner < 8) s.backupMask |= static_cast<uint8_t>(1u << s.owner);
    s.lastLaunched = kNone;
    return s;
}

State afterSwitch(State s, int target) {
    s.owner = target;
    s.lastLaunched = target;
    return s;
}

State afterSameSlotLaunch(State s, int target) {
    s.lastLaunched = target;
    return s;
}

State afterWipe(State s, int slot) {
    if (slot >= 0 && slot < 8) s.backupMask &= static_cast<uint8_t>(~(1u << slot));
    if (s.owner == slot) {
        s.owner = kNone;
        s.lastLaunched = kNone;
    }
    return s;
}

std::string serialize(const State& s) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d %d %u", s.owner, s.lastLaunched, static_cast<unsigned>(s.backupMask));
    return buf;
}

State parse(const std::string& text) {
    State s;
    int owner, last;
    unsigned mask;
    if (sscanf(text.c_str(), "%d %d %u", &owner, &last, &mask) != 3) return s;
    s.known = true;
    s.owner = owner;
    s.lastLaunched = last;
    s.backupMask = static_cast<uint8_t>(mask);
    return s;
}
}  // namespace vault
