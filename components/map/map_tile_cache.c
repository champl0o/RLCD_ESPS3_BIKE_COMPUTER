#include "map_tile_cache.h"
#include <string.h>

bool map_tile_cache_init(map_tile_cache_t *c, map_tile_loader_t inner, void *inner_ctx,
                         uint8_t *store, size_t slot_cap, map_cache_slot_t *slots,
                         unsigned nslots) {
  if (!c || !inner || !store || !slots || slot_cap == 0 || slot_cap > UINT16_MAX || nslots == 0)
    return false;
  memset(c, 0, sizeof *c);
  c->inner = inner;
  c->inner_ctx = inner_ctx;
  c->store = store;
  c->slot_cap = slot_cap;
  c->slots = slots;
  c->nslots = nslots;
  memset(slots, 0, nslots * sizeof *slots);
  return true;
}

void map_tile_cache_clear(map_tile_cache_t *c) {
  if (!c) return;
  memset(c->slots, 0, c->nslots * sizeof *c->slots);
}

size_t map_tile_cache_load(void *ctx, int z, int32_t x, int32_t y, uint8_t *buf, size_t cap) {
  map_tile_cache_t *c = ctx;
  if (!c || !buf) return 0;

  for (unsigned i = 0; i < c->nslots; i++) {
    map_cache_slot_t *s = &c->slots[i];
    if (s->used && s->x == x && s->y == y && s->z == z) {
      if (s->len > cap) return s->len; /* the renderer rejects it as too long */
      memcpy(buf, c->store + (size_t)i * c->slot_cap, s->len);
      s->stamp = ++c->clock;
      c->hits++;
      return s->len;
    }
  }

  c->misses++;
  size_t len = c->inner(c->inner_ctx, z, x, y, buf, cap);
  if (len > cap || len > c->slot_cap) return len; /* corrupt claim or too big: no caching */

  unsigned victim = 0;
  for (unsigned i = 0; i < c->nslots; i++) {
    if (!c->slots[i].used) { victim = i; break; }
    if (c->slots[i].stamp < c->slots[victim].stamp) victim = i;
  }
  map_cache_slot_t *s = &c->slots[victim];
  s->used = true;
  s->x = x;
  s->y = y;
  s->z = z;
  s->len = (uint16_t)len;
  s->stamp = ++c->clock;
  if (len) memcpy(c->store + (size_t)victim * c->slot_cap, buf, len);
  return len;
}
