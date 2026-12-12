#pragma once
// BootState - the records in the "tbstate" partition, shared by the bootloader and T-Boot.
//
// Each of its two sectors is a list of 32 byte records that is only appended to:
//   sector 0  which T-Boot place starts (TRIAL, ATTEMPT, CONFIRM, REJECT); flashing over USB blanks it
//   sector 1  finished migrations (NVS_DONE, STORAGE_DONE); an update over USB never touches it
// Anything that is not a valid record is skipped: a half written record after a power loss, or
// remains of an earlier firmware. Plain C without allocation, host tests in test/test_boot_state.
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BS_SECTOR 4096u
#define BS_RECORD 32u
#define BS_MAX_ATTEMPTS 3

enum {
    BS_TRIAL = 1,    // start this place next, it has to confirm
    BS_ATTEMPT,      // written by the bootloader before each start of the trial
    BS_CONFIRM,      // this place works and is the active one
    BS_REJECT,       // the trial of this place failed, the other place is active
    BS_NVS_DONE = 16,
    BS_STORAGE_DONE,
};

typedef struct {
    uint8_t active;        // 1 (factory) or 2 (tboot2)
    uint8_t trial;         // place on trial, 0 = none
    uint8_t attempts;      // starts of the trial so far
    uint8_t rejected;      // place whose last trial failed, 0 = none
    bool nvs_done;
    bool storage_done;
    uint32_t valid;        // number of valid records
    uint32_t free_offset;  // where the next record goes, BS_SECTOR = full
} bs_state_t;

typedef struct {
    uint8_t place;   // place to start
    uint8_t append;  // record to write before starting (BS_ATTEMPT, BS_REJECT for the trial) or 0
} bs_choice_t;

void bs_encode(uint8_t type, uint8_t place, uint8_t out[BS_RECORD]);
void bs_scan(const uint8_t *sector, bs_state_t *out);
bs_choice_t bs_choose(const bs_state_t *s);

#ifdef __cplusplus
}
#endif
