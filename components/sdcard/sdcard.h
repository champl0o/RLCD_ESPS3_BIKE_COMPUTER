#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool sd_card_is_mounted(void);
typedef void (*sd_card_mounted_callback_t)(void *arg);
esp_err_t sd_card_mount(sd_card_mounted_callback_t callback);
esp_err_t sd_card_unmount(void);

/* Capacity and used bytes of the mounted card. The first call after mount scans
 * the FAT and can take seconds on a large card; later calls are cached. */
esp_err_t sd_card_get_usage(uint64_t *total_bytes, uint64_t *used_bytes);

/* Reads exactly buffer_size bytes; a shorter file is an error. */
esp_err_t sd_card_read_file(const char *path, uint8_t *buffer,
                            size_t buffer_size);
esp_err_t sd_card_write_file(const char *path, const uint8_t *buffer,
                             size_t buffer_size);
