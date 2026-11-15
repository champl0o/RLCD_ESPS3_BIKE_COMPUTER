#include "../../components/map/map_tile_cache.c"
#include "unity.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

typedef struct {
  int calls;
  int32_t last_x, last_y;
  size_t forced; /* !=0: return this length without writing */
  int absent_x;  /* tiles with this x do not exist */
} inner_t;

static size_t inner_load(void *ctx, int z, int32_t x, int32_t y, uint8_t *buf, size_t cap) {
  inner_t *in = ctx;
  in->calls++;
  in->last_x = x;
  in->last_y = y;
  if (in->forced) return in->forced;
  if (x == in->absent_x) return 0;
  size_t n = 10 + (size_t)(x & 7);
  if (n > cap) return 0;
  for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)(x * 31 + y * 7 + (int)i + z);
  return n;
}

#define SLOTS 3
#define CAP 32
static uint8_t store[SLOTS * CAP];
static map_cache_slot_t slots[SLOTS];
static map_tile_cache_t cache;
static inner_t in;
static uint8_t buf[64];

static void fresh(void) {
  memset(&in, 0, sizeof in);
  in.absent_x = -999;
  TEST_ASSERT_TRUE(map_tile_cache_init(&cache, inner_load, &in, store, CAP, slots, SLOTS));
}

static size_t get(int32_t x, int32_t y) { return map_tile_cache_load(&cache, 15, x, y, buf, sizeof buf); }

void test_second_request_is_served_from_the_cache_with_identical_bytes(void) {
  fresh();
  size_t n1 = get(5, 6);
  uint8_t first[64];
  memcpy(first, buf, n1);
  memset(buf, 0xEE, sizeof buf);
  size_t n2 = get(5, 6);
  TEST_ASSERT_EQUAL_INT(1, in.calls);
  TEST_ASSERT_EQUAL_UINT(n1, n2);
  TEST_ASSERT_EQUAL_MEMORY(first, buf, n1);
  TEST_ASSERT_EQUAL_UINT(1, cache.hits);
  TEST_ASSERT_EQUAL_UINT(1, cache.misses);
}

void test_x_y_and_zoom_are_all_part_of_the_key(void) {
  fresh();
  get(1, 2);
  get(2, 1);
  map_tile_cache_load(&cache, 14, 1, 2, buf, sizeof buf);
  TEST_ASSERT_EQUAL_INT(3, in.calls);
}

void test_absent_tile_is_cached_as_absent(void) {
  fresh();
  in.absent_x = 7;
  TEST_ASSERT_EQUAL_UINT(0, get(7, 1));
  TEST_ASSERT_EQUAL_UINT(0, get(7, 1));
  TEST_ASSERT_EQUAL_INT(1, in.calls);
}

void test_clear_forgets_everything_including_absent_tiles(void) {
  fresh();
  in.absent_x = 7;
  get(7, 1);
  in.absent_x = -999; /* the card was inserted meanwhile */
  map_tile_cache_clear(&cache);
  TEST_ASSERT_TRUE(get(7, 1) > 0);
  TEST_ASSERT_EQUAL_INT(2, in.calls);
}

void test_least_recently_used_slot_is_evicted(void) {
  fresh();
  get(1, 0); get(2, 0); get(3, 0);      /* full */
  get(1, 0);                            /* 1 is now fresh, 2 is the oldest */
  get(4, 0);                            /* evicts 2 */
  int calls = in.calls;
  get(1, 0); get(3, 0); get(4, 0);
  TEST_ASSERT_EQUAL_INT(calls, in.calls); /* all three still cached */
  get(2, 0);
  TEST_ASSERT_EQUAL_INT(calls + 1, in.calls); /* 2 was dropped */
}

void test_tile_larger_than_a_slot_is_passed_through_and_not_cached(void) {
  fresh();
  in.forced = CAP + 1;
  TEST_ASSERT_EQUAL_UINT(CAP + 1, get(1, 1));
  TEST_ASSERT_EQUAL_UINT(CAP + 1, get(1, 1));
  TEST_ASSERT_EQUAL_INT(2, in.calls);
}

void test_length_above_caller_buffer_is_reported_and_not_cached(void) {
  fresh();
  in.forced = 1000; /* more than cap: the renderer must see it and call it corrupt */
  TEST_ASSERT_EQUAL_UINT(1000, map_tile_cache_load(&cache, 15, 1, 1, buf, 16));
  TEST_ASSERT_EQUAL_UINT(1000, map_tile_cache_load(&cache, 15, 1, 1, buf, 16));
  TEST_ASSERT_EQUAL_INT(2, in.calls);
}

void test_hit_for_a_smaller_caller_buffer_does_not_overrun_it(void) {
  fresh();
  size_t n = get(3, 3); /* 13 bytes cached */
  uint8_t small[8];
  memset(small, 0xAA, sizeof small);
  size_t r = map_tile_cache_load(&cache, 15, 3, 3, small, sizeof small);
  TEST_ASSERT_EQUAL_UINT(n, r); /* > cap: tells the renderer it does not fit */
  for (size_t i = 0; i < sizeof small; i++) TEST_ASSERT_EQUAL_HEX8(0xAA, small[i]);
}

void test_slots_do_not_overwrite_each_others_bytes(void) {
  fresh();
  uint8_t a[64], b[64];
  size_t na = get(1, 9); memcpy(a, buf, na);
  size_t nb = get(2, 9); memcpy(b, buf, nb);
  get(1, 9);
  TEST_ASSERT_EQUAL_MEMORY(a, buf, na);
  get(2, 9);
  TEST_ASSERT_EQUAL_MEMORY(b, buf, nb);
  TEST_ASSERT_EQUAL_INT(2, in.calls);
}

void test_init_rejects_bad_arguments(void) {
  TEST_ASSERT_FALSE(map_tile_cache_init(NULL, inner_load, &in, store, CAP, slots, SLOTS));
  TEST_ASSERT_FALSE(map_tile_cache_init(&cache, NULL, &in, store, CAP, slots, SLOTS));
  TEST_ASSERT_FALSE(map_tile_cache_init(&cache, inner_load, &in, NULL, CAP, slots, SLOTS));
  TEST_ASSERT_FALSE(map_tile_cache_init(&cache, inner_load, &in, store, 0, slots, SLOTS));
  TEST_ASSERT_FALSE(map_tile_cache_init(&cache, inner_load, &in, store, 70000, slots, SLOTS));
  TEST_ASSERT_FALSE(map_tile_cache_init(&cache, inner_load, &in, store, CAP, slots, 0));
  TEST_ASSERT_EQUAL_UINT(0, map_tile_cache_load(NULL, 15, 0, 0, buf, sizeof buf));
  map_tile_cache_clear(NULL);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_second_request_is_served_from_the_cache_with_identical_bytes);
  RUN_TEST(test_x_y_and_zoom_are_all_part_of_the_key);
  RUN_TEST(test_absent_tile_is_cached_as_absent);
  RUN_TEST(test_clear_forgets_everything_including_absent_tiles);
  RUN_TEST(test_least_recently_used_slot_is_evicted);
  RUN_TEST(test_tile_larger_than_a_slot_is_passed_through_and_not_cached);
  RUN_TEST(test_length_above_caller_buffer_is_reported_and_not_cached);
  RUN_TEST(test_hit_for_a_smaller_caller_buffer_does_not_overrun_it);
  RUN_TEST(test_slots_do_not_overwrite_each_others_bytes);
  RUN_TEST(test_init_rejects_bad_arguments);
  return UNITY_END();
}
