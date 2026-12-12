#pragma once
#include <Arduino.h>
#include <UpdateInfo.h>

// Writes a new T-Boot into the place that is not running. The running T-Boot stays untouched; the new
// one starts as a trial (see app/SelfState.h) and has to confirm that it works.
//
// The first sector is written last, so an interrupted write never looks like an image.
namespace SelfUpdater {
enum class State { Idle, Running, Ready, Error };  // Ready: waits for restart()

bool start(const updateinfo::Info& info);  // false while running, or if an update is not possible
State state();
uint32_t bytesDone();
uint32_t bytesTotal();
String message();
void restart();  // after Ready: starts the new T-Boot
void reset();    // back to Idle after Error

// At start: place 1 without an image (interrupted update while place 2 was running) gets a copy of the
// running T-Boot, because the "back to T-Boot" of firmwares checks place 1. Takes some seconds.
void repair(void (*announce)());
}  // namespace SelfUpdater
