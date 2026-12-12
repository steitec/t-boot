#include "boot_state.h"

#include <string.h>

// Record: magic (4), type (1), place (1), zero (22), CRC32 of the first 28 bytes (4), little endian.
#define MAGIC 0x53425442u  // "BTBS"
#define CRC_AT 28u

static uint32_t crc32(const uint8_t *d, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *d++;
        for (int i = 0; i < 8; ++i) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

static void put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool blank(const uint8_t *r)
{
    for (uint32_t i = 0; i < BS_RECORD; ++i) {
        if (r[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

void bs_encode(uint8_t type, uint8_t place, uint8_t out[BS_RECORD])
{
    memset(out, 0, BS_RECORD);
    put32(out, MAGIC);
    out[4] = type;
    out[5] = place;
    put32(out + CRC_AT, crc32(out, CRC_AT));
}

void bs_scan(const uint8_t *sector, bs_state_t *s)
{
    memset(s, 0, sizeof(*s));
    s->active = 1;
    for (uint32_t off = 0; off < BS_SECTOR; off += BS_RECORD) {
        const uint8_t *r = sector + off;
        if (blank(r)) {
            continue;
        }
        s->free_offset = off + BS_RECORD;  // behind the last used record, valid or not
        if (get32(r) != MAGIC || get32(r + CRC_AT) != crc32(r, CRC_AT)) {
            continue;
        }
        s->valid++;
        const uint8_t type = r[4], place = r[5];
        if (type == BS_NVS_DONE) {
            s->nvs_done = true;
        } else if (type == BS_STORAGE_DONE) {
            s->storage_done = true;
        }
        if (place != 1 && place != 2) {
            continue;
        }
        switch (type) {
        case BS_TRIAL:
            s->trial = place;
            s->attempts = 0;
            s->rejected = 0;
            break;
        case BS_ATTEMPT:
            if (place == s->trial) {
                s->attempts++;
            }
            break;
        case BS_CONFIRM:
            s->active = place;
            s->trial = 0;
            s->rejected = 0;
            break;
        case BS_REJECT:
            s->active = 3 - place;
            s->trial = 0;
            s->rejected = place;
            break;
        default:
            break;
        }
    }
}

bs_choice_t bs_choose(const bs_state_t *s)
{
    bs_choice_t c = { s->active, 0 };
    // Without room for a record the attempts could not be counted: do not try at all.
    if (s->trial && s->free_offset < BS_SECTOR) {
        if (s->attempts < BS_MAX_ATTEMPTS) {
            c.place = s->trial;
            c.append = BS_ATTEMPT;
        } else {
            c.append = BS_REJECT;
        }
    }
    return c;
}
