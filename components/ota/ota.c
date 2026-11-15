#include "ota.h"
#include "esp_log.h"
#include "sdcard.h"
#include <stdio.h>

#define OTA_UPDATE_FILE_PATH "/sdcard/firmware.bin"
#define OTA_UPDATE_MAX_SIZE_BYTES (1024 * 1024 * 3) // 3 MB

#define THRESHOLD_BATTERY_PCT 40

static const char *TAG = "ota";

bool ota_context_allows_update(const ota_context_t *ctx) {
  if (!ctx)
    return false;
  if (!ctx->sd_mounted)
    return false;
  if (!ctx->battery_valid || ctx->battery_pct < THRESHOLD_BATTERY_PCT)
    return false;
  if (ctx->recording_or_paused)
    return false;

  return true;
}

bool ota_image_file_ok(void) {
  FILE *file = fopen(OTA_UPDATE_FILE_PATH, "rb");
  if (!file)
    return false;

  long size = -1;
  if (fseek(file, 0, SEEK_END) == 0)
    size = ftell(file);
  fclose(file);

  if (size < 0) {
    ESP_LOGE(TAG, "Failed to get file size for %s", OTA_UPDATE_FILE_PATH);
    return false;
  }
  if (size == 0) {
    ESP_LOGW(TAG, "%s is empty", OTA_UPDATE_FILE_PATH);
    return false;
  }

  return size <= OTA_UPDATE_MAX_SIZE_BYTES;
}

bool check_ota_update_available(const ota_context_t *ctx,
                                ota_update_available_callback_t callback) {
  if (!ota_context_allows_update(ctx) || !ota_image_file_ok()) {
    return false;
  }

  if (callback)
    callback();

  return true;
}
