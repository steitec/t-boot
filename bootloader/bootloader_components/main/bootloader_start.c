/*
 * T-Boot second stage bootloader.
 *
 * Based on the ESP-IDF "bootloader_override" example
 * (SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD,
 *  SPDX-License-Identifier: Apache-2.0).
 *
 * Boot rule:
 *   - Hard resets (power on, brown-out, USB reset, glitches, system watchdogs)
 *     always start the factory partition, i.e. the T-Boot launcher.
 *   - Soft resets (esp_restart, panic, task/interrupt watchdogs, deep sleep
 *     wake-up) follow otadata as usual. A firmware started by T-Boot therefore
 *     survives its own restarts, and T-Boot starts a slot by setting otadata
 *     and calling esp_restart().
 *
 * T-Boot exists twice ("factory" = place 1, "tboot2" = place 2) so that it can
 * update itself and fall back. The records in "tbstate" (lib/BootState) tell
 * which place starts. The first start with this layout also moves the NVS.
 */
#include <string.h>
#include <stdbool.h>
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "soc/reset_reasons.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "bootloader_flash_priv.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"
#include "esp_rom_crc.h"
#include "boot_state.h"

static const char *TAG = "tboot-bl";

static bool is_hard_reset(soc_reset_reason_t r)
{
    switch (r) {
    case RESET_REASON_CHIP_POWER_ON:   // also chip brown-out / super watchdog
    case RESET_REASON_SYS_BROWN_OUT:
    case RESET_REASON_SYS_RTC_WDT:
    case RESET_REASON_SYS_SUPER_WDT:
    case RESET_REASON_SYS_CLK_GLITCH:
    case RESET_REASON_CORE_EFUSE_CRC:
    case RESET_REASON_CORE_USB_UART:
    case RESET_REASON_CORE_USB_JTAG:
    case RESET_REASON_CORE_PWR_GLITCH:
        return true;
    default:
        return false;
    }
}

#define SUBTYPE_TBSTATE 0x40     // data partition of the boot state records, see partitions.csv
#define OLD_NVS_OFFSET  0x9000   // NVS before T-Boot 0.3.0, kept untouched
#define OLD_NVS_SIZE    0x6000

static uint32_t s_sector[BS_SECTOR / 4];
static uint32_t s_verify[BS_SECTOR / 4];

static bool find_data_partition(uint8_t subtype, esp_partition_pos_t *pos)
{
    const esp_partition_info_t *t = bootloader_mmap(ESP_PARTITION_TABLE_OFFSET, ESP_PARTITION_TABLE_MAX_LEN);
    bool found = false;
    if (!t) {
        return false;
    }
    for (int i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && t[i].magic == ESP_PARTITION_MAGIC; i++) {
        if (t[i].type == PART_TYPE_DATA && t[i].subtype == subtype) {
            *pos = t[i].pos;
            found = true;
            break;
        }
    }
    bootloader_munmap(t);
    return found;
}

static bool read_state(uint32_t sector, bs_state_t *st)
{
    if (bootloader_flash_read(sector, s_sector, BS_SECTOR, false) != ESP_OK) {
        return false;
    }
    bs_scan((const uint8_t *)s_sector, st);
    return true;
}

static bool append_record(uint32_t sector, const bs_state_t *st, uint8_t type, uint8_t place)
{
    uint32_t rec[BS_RECORD / 4], back[BS_RECORD / 4];
    if (st->free_offset >= BS_SECTOR) {
        return false;
    }
    bs_encode(type, place, (uint8_t *)rec);
    return bootloader_flash_write(sector + st->free_offset, rec, sizeof(rec), false) == ESP_OK &&
           bootloader_flash_read(sector + st->free_offset, back, sizeof(back), false) == ESP_OK &&
           memcmp(rec, back, sizeof(rec)) == 0;
}

// At least one page header with a correct CRC (see nvs_page.hpp).
static bool old_nvs_valid(void)
{
    for (uint32_t off = 0; off < OLD_NVS_SIZE; off += BS_SECTOR) {
        uint32_t h[8];
        if (bootloader_flash_read(OLD_NVS_OFFSET + off, h, sizeof(h), false) != ESP_OK) {
            continue;
        }
        if (h[0] != 0xFFFFFFFF && h[7] == esp_rom_crc32_le(0xFFFFFFFF, (const uint8_t *)&h[1], 24)) {
            return true;
        }
    }
    return false;
}

static bool copy_old_nvs(const esp_partition_pos_t *nvs)
{
    if (bootloader_flash_erase_range(nvs->offset, nvs->size) != ESP_OK) {
        return false;
    }
    if (!old_nvs_valid()) {
        ESP_LOGI(TAG, "no old nvs, starting with an empty one");
        return true;
    }
    for (uint32_t off = 0; off < OLD_NVS_SIZE; off += BS_SECTOR) {
        if (bootloader_flash_read(OLD_NVS_OFFSET + off, s_sector, BS_SECTOR, false) != ESP_OK ||
            bootloader_flash_write(nvs->offset + off, s_sector, BS_SECTOR, false) != ESP_OK ||
            bootloader_flash_read(nvs->offset + off, s_verify, BS_SECTOR, false) != ESP_OK ||
            memcmp(s_sector, s_verify, BS_SECTOR) != 0) {
            return false;
        }
    }
    ESP_LOGI(TAG, "nvs moved to 0x%x", nvs->offset);
    return true;
}

// Once, before any app opens the NVS. Without the final record the next start repeats it.
static void migrate_nvs(uint32_t sector)
{
    bs_state_t st;
    esp_partition_pos_t nvs;
    if (!read_state(sector, &st) || st.nvs_done) {
        return;
    }
    if (!find_data_partition(PART_SUBTYPE_DATA_WIFI, &nvs) || nvs.offset < OLD_NVS_OFFSET + OLD_NVS_SIZE ||
        nvs.size < OLD_NVS_SIZE) {
        return;
    }
    if (!copy_old_nvs(&nvs)) {
        ESP_LOGE(TAG, "moving the nvs failed");
        return;
    }
    if (st.valid == 0 && st.free_offset != 0) {  // remains of an earlier firmware
        bootloader_flash_erase_range(sector, BS_SECTOR);
        st.free_offset = 0;
    }
    if (!append_record(sector, &st, BS_NVS_DONE, 0)) {
        ESP_LOGE(TAG, "cannot record the nvs move");
    }
}

static bool image_ok(const esp_partition_pos_t *pos)
{
    esp_image_metadata_t meta;
    return pos->size != 0 && esp_image_verify(ESP_IMAGE_VERIFY_SILENT, pos, &meta) == ESP_OK;
}

// Puts the T-Boot place to start into bs->factory and the other one into bs->test, so that every
// way that leads to the factory app, also the fallbacks of the IDF, ends in the right T-Boot.
static void select_place(bootloader_state_t *bs, uint32_t sector, bool starting)
{
    const esp_partition_pos_t places[2] = { bs->factory, bs->test };
    bs_state_t st;
    if (places[1].size == 0 || !read_state(sector, &st)) {
        return;
    }
    uint8_t place = st.active;
    if (starting) {
        const bs_choice_t c = bs_choose(&st);
        // An attempt that cannot be counted is not made.
        if (c.append == 0 || append_record(sector, &st, c.append, st.trial)) {
            place = c.place;
        }
        if (!image_ok(&places[place - 1]) && image_ok(&places[2 - place])) {
            ESP_LOGE(TAG, "T-Boot place %d is invalid", place);
            place = 3 - place;
        }
        ESP_LOGI(TAG, "T-Boot place %d", place);
    }
    bs->factory = places[place - 1];
    bs->test = places[2 - place];
}

void __attribute__((noreturn)) call_start_cpu0(void)
{
    if (bootloader_init() != ESP_OK) {
        bootloader_reset();
    }

    bootloader_state_t bs = {0};
    if (!bootloader_utility_load_partition_table(&bs)) {
        ESP_LOGE(TAG, "load partition table error!");
        bootloader_reset();
    }

    esp_partition_pos_t state = {0};
    const bool has_state = find_data_partition(SUBTYPE_TBSTATE, &state) && state.size >= 2 * BS_SECTOR;
    if (has_state) {
        migrate_nvs(state.offset + BS_SECTOR);
    }

    const soc_reset_reason_t reason = esp_rom_get_reset_reason(0);
    int boot_index;
    if (is_hard_reset(reason) && bs.factory.size != 0) {
        boot_index = FACTORY_INDEX;
        ESP_LOGI(TAG, "reset reason 0x%02x: hard reset -> T-Boot (factory)", reason);
    } else {
        boot_index = bootloader_utility_get_selected_boot_partition(&bs);
        ESP_LOGI(TAG, "reset reason 0x%02x: soft reset -> otadata selection %d", reason, boot_index);
    }
    if (boot_index == INVALID_INDEX) {
        bootloader_reset();
    }
    if (has_state) {
        select_place(&bs, state.offset, boot_index == FACTORY_INDEX);
    }

    // Falls back to other partitions (and finally factory) if the image is invalid.
    bootloader_utility_load_boot_image(&bs, boot_index);
}

// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}
