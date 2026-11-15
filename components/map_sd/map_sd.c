#include "map_sd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "map_tile_cache.h"
#include "sdcard.h"
#include <stdio.h>
#include <sys/stat.h>

#define CACHE_SLOTS 10
#define CACHE_SLOT_CAP 4096

static const char *TAG = "map_sd";

static map_tile_cache_t cache;
static bool cache_ready;

/* The tile file is hostile input: its size is checked before reading and a
 * short read means "no tile". A file longer than cap is reported with its real
 * length, so that the renderer counts it as corrupt instead of truncating it. */
static size_t read_tile(void *ctx, int z, int32_t x, int32_t y, uint8_t *buf, size_t cap) {
  (void)ctx;
  if (!sd_card_is_mounted())
    return 0;

  char path[64];
  int n = snprintf(path, sizeof path, MAP_SD_ROOT "/%d/%ld/%ld.bkm", z, (long)x, (long)y);
  if (n < 0 || (size_t)n >= sizeof path)
    return 0;

  struct stat st;
  if (stat(path, &st) != 0 || st.st_size <= 0)
    return 0;
  if ((size_t)st.st_size > cap)
    return (size_t)st.st_size;

  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;
  size_t got = fread(buf, 1, (size_t)st.st_size, f);
  fclose(f);
  return got == (size_t)st.st_size ? got : 0;
}

void map_sd_init(void) {
  if (cache_ready)
    return;
  uint8_t *store = heap_caps_malloc((size_t)CACHE_SLOTS * CACHE_SLOT_CAP, MALLOC_CAP_8BIT);
  map_cache_slot_t *slots = heap_caps_malloc(CACHE_SLOTS * sizeof *slots, MALLOC_CAP_8BIT);
  if (store && slots && map_tile_cache_init(&cache, read_tile, NULL, store, CACHE_SLOT_CAP, slots, CACHE_SLOTS)) {
    cache_ready = true;
    ESP_LOGI(TAG, "Tile cache: %d x %d bytes", CACHE_SLOTS, CACHE_SLOT_CAP);
    return;
  }
  ESP_LOGW(TAG, "No memory for the tile cache, reading tiles without it");
  heap_caps_free(store);
  heap_caps_free(slots);
}

map_tile_loader_t map_sd_loader(void) {
  return cache_ready ? map_tile_cache_load : read_tile;
}

void *map_sd_loader_ctx(void) { return cache_ready ? &cache : NULL; }

void map_sd_invalidate(void) {
  if (cache_ready)
    map_tile_cache_clear(&cache);
}
