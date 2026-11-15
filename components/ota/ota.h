#pragma once

#include <stdbool.h>

typedef struct {
  bool sd_mounted;
  bool battery_valid;
  int battery_pct;
  bool recording_or_paused;
} ota_context_t;

bool ota_context_allows_update(const ota_context_t *ctx);

bool ota_image_file_ok(void);

typedef void (*ota_update_available_callback_t)(void);
bool check_ota_update_available(const ota_context_t *ctx,
                                ota_update_available_callback_t callback);
