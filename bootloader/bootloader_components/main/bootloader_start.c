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
 */
#include <stdbool.h>
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "soc/reset_reasons.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"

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

    // Falls back to other partitions (and finally factory) if the image is invalid.
    bootloader_utility_load_boot_image(&bs, boot_index);
}

// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}
