#ifndef MAP_TILE_CACHE_H
#define MAP_TILE_CACHE_H

/* LRU cache in front of a tile loader. The map is redrawn about once a second
 * and neighbouring frames need almost the same tiles, so without it the SD card
 * is read 10-30 times a second for the same 4 KB. Absent tiles are cached too
 * (a file lookup that fails is not free either); map_tile_cache_clear() drops
 * everything, call it when the card is (re)mounted.
 *
 * No heap, no ESP-IDF: the caller gives the storage (slots * slot_cap bytes
 * and an array of slot descriptors), which on the board lives in PSRAM. */

#include "map_render.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  int32_t x, y;
  int z;
  uint16_t len; /* 0: the tile is absent */
  bool used;
  uint32_t stamp; /* last use, for LRU */
} map_cache_slot_t;

typedef struct {
  map_tile_loader_t inner;
  void *inner_ctx;
  uint8_t *store;
  size_t slot_cap;
  map_cache_slot_t *slots;
  unsigned nslots;
  uint32_t clock;
  unsigned hits, misses;
} map_tile_cache_t;

/* false if an argument is NULL/zero or slot_cap does not fit uint16_t */
bool map_tile_cache_init(map_tile_cache_t *c, map_tile_loader_t inner, void *inner_ctx,
                         uint8_t *store, size_t slot_cap, map_cache_slot_t *slots,
                         unsigned nslots);
void map_tile_cache_clear(map_tile_cache_t *c);

/* Has the map_tile_loader_t signature: pass (cache, map_tile_cache_load) to the renderer.
 * A tile longer than slot_cap is passed through without being cached. */
size_t map_tile_cache_load(void *ctx, int z, int32_t x, int32_t y, uint8_t *buf, size_t cap);

#endif
