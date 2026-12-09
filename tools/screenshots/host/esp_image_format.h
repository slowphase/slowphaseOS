#pragma once
#include "esp_partition.h"
typedef struct { uint32_t offset; uint32_t size; } esp_partition_pos_t;
typedef struct { uint8_t magic, segment_count, spi_mode, spi_speed_size; uint32_t entry_addr; uint8_t pad[16]; } esp_image_header_t;
typedef struct { uint32_t load_addr, data_len; } esp_image_segment_header_t;
typedef struct { uint32_t start_addr; esp_image_header_t image; esp_image_segment_header_t segments[16]; uint32_t segment_data[16]; uint32_t image_len; uint8_t image_digest[32]; } esp_image_metadata_t;
esp_err_t esp_image_get_metadata(const esp_partition_pos_t *, esp_image_metadata_t *);
