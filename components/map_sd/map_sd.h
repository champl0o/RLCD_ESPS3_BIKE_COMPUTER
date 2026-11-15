#pragma once

#include "map_render.h"

/* Tile source for the map: /sdcard/map/15/<x>/<y>.bkm behind an LRU cache. */
#define MAP_SD_ROOT "/sdcard/map"
#define MAP_SD_TILE_CAP 8192 /* the renderer's working buffer must be this large */

/* Allocates the cache; without memory the tiles are simply read uncached. */
void map_sd_init(void);

/* The loader and its context, to put into a map_tile_source_t. */
map_tile_loader_t map_sd_loader(void);
void *map_sd_loader_ctx(void);

/* Forget cached tiles (including "absent" ones): call when the card is (re)mounted. */
void map_sd_invalidate(void);
