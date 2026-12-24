#pragma once
#include <ImageWriter.h>
#include <esp_image_format.h>
#include <esp_partition.h>

// An app partition as target for ImageWriter.
struct PartitionFlash {
    const esp_partition_t* part;
    uint32_t size() const { return part->size; }
    bool erase(uint32_t off, uint32_t len) { return esp_partition_erase_range(part, off, len) == ESP_OK; }
    bool write(uint32_t off, const uint8_t* d, uint32_t len) {
        return esp_partition_write(part, off, d, len) == ESP_OK;
    }
    bool verify() {
        esp_image_metadata_t meta;
        const esp_partition_pos_t pos = {part->address, part->size};
        return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) == ESP_OK;
    }
};

using PartitionWriter = ImageWriter<PartitionFlash>;
