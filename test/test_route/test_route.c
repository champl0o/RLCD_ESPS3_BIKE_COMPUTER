#include "../../components/navigation/route.c"
#include "unity.h"
#include <math.h>
#include <stdlib.h>

void setUp(void) {}
void tearDown(void) {}

#define LAT0 49.8397
#define LON0 24.0297

static void at(double north_m, double east_m, double lat0, double *lat, double *lon) {
  *lat = lat0 + north_m / M_PER_DEG;
  *lon = LON0 + east_m / (M_PER_DEG * cos(lat0 * M_PI / 180.0));
}

static void add_m(route_t *r, double north_m, double east_m) {
  double la, lo;
  at(north_m, east_m, LAT0, &la, &lo);
  route_add(r, la, lo);
}

/* straight line going north, a point every `step` metres */
static void north_line(route_t *r, double length, double step, double east) {
  route_init(r);
  for (double y = 0; y <= length + 1e-9; y += step) add_m(r, y, east);
  route_finish(r);
}

static void locate_m(const route_t *r, double north_m, double east_m, uint16_t hint, route_nav_t *o) {
  double la, lo;
  at(north_m, east_m, LAT0, &la, &lo);
  route_locate(r, la, lo, hint, o);
}

static route_t R; /* big, keep it off the stack */

void test_straight_route_length_and_point_count(void) {
  north_line(&R, 1000, 10, 0);
  TEST_ASSERT_EQUAL_UINT16(101, R.n);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 1000.0, route_length_m(&R));
}

void test_spacing_filter_drops_close_points_but_keeps_the_end(void) {
  route_init(&R);
  for (int i = 0; i <= 100; i++) add_m(&R, i * 1.0, 0); /* 1 m apart, filter is 8 m */
  route_finish(&R);
  TEST_ASSERT_TRUE(R.n < 20);
  double lat = (double)R.pts[R.n - 1].lat_e7 / 1e7, la, lo;
  at(100, 0, LAT0, &la, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-7, la, lat); /* the last point survived */
  TEST_ASSERT_FLOAT_WITHIN(1.0, 100.0, route_length_m(&R));
}

void test_finish_does_not_duplicate_a_kept_last_point(void) {
  north_line(&R, 100, 10, 0);
  uint16_t n = R.n;
  route_finish(&R);
  TEST_ASSERT_EQUAL_UINT16(n, R.n);
}

void test_invalid_points_are_ignored(void) {
  route_init(&R);
  route_add(&R, NAN, 24);
  route_add(&R, 49, INFINITY);
  route_add(&R, 91, 24);
  route_add(&R, 49, 181);
  route_add(NULL, 49, 24);
  TEST_ASSERT_EQUAL_UINT16(0, R.n);
}

void test_thinning_keeps_any_long_track_inside_the_buffer(void) {
  route_init(&R);
  for (int i = 0; i <= 30000; i++) add_m(&R, i * 1.0, 0); /* 30 km, 1 m steps */
  route_finish(&R);
  TEST_ASSERT_TRUE(R.n <= ROUTE_MAX_POINTS);
  TEST_ASSERT_EQUAL_UINT(1, R.thinned); /* spacing doubled, so it does not thin again and again */
  TEST_ASSERT_FLOAT_WITHIN(60.0, 30000.0, route_length_m(&R));
  double la, lo;
  at(30000, 0, LAT0, &la, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, la, (double)R.pts[R.n - 1].lat_e7 / 1e7);
  /* the thinned line is still the same line: a point on it is ~0 m away */
  route_nav_t nav;
  locate_m(&R, 12345, 0, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_TRUE(nav.valid);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 0.0, nav.off_route_m);
  TEST_ASSERT_FLOAT_WITHIN(40.0, 12345.0, nav.along_m);
}

void test_cumulative_distance_is_monotonic_after_thinning(void) {
  route_init(&R);
  for (int i = 0; i <= 5000; i++) add_m(&R, i * 3.0, (i % 7) * 2.0);
  route_finish(&R);
  for (uint16_t i = 1; i < R.n; i++) TEST_ASSERT_TRUE(R.cum_m[i] > R.cum_m[i - 1]);
}

void test_position_beside_the_route(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 500, 20, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_TRUE(nav.valid);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 20.0, nav.off_route_m);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 500.0, nav.along_m);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 500.0, nav.remaining_m);
  /* target 80 m ahead on the line, we are 20 m east of it: bearing = north turned west */
  TEST_ASSERT_FLOAT_WITHIN(0.5, 360.0 - atan(20.0 / 80.0) * 180.0 / M_PI, nav.bearing_deg);
}

void test_position_on_the_other_side_bears_east_of_north(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 500, -20, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FLOAT_WITHIN(0.5, atan(20.0 / 80.0) * 180.0 / M_PI, nav.bearing_deg);
}

void test_before_the_start_projects_to_the_first_point(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, -100, 0, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 100.0, nav.off_route_m);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0.0, nav.along_m);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 1000.0, nav.remaining_m);
}

void test_after_the_end_remaining_is_zero_and_target_is_the_end(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 1100, 0, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 100.0, nav.off_route_m);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 0.0, nav.remaining_m);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 180.0, nav.bearing_deg); /* the end is behind us (south) */
}

void test_target_near_the_end_is_clamped_to_the_last_point(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 980, 0, ROUTE_NO_HINT, &nav);
  double la, lo;
  at(1000, 0, LAT0, &la, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-6, la, nav.target_lat);
  TEST_ASSERT_DOUBLE_WITHIN(2e-6, lo, nav.target_lon);
}

void test_corner_target_follows_the_route_not_a_straight_line(void) {
  route_init(&R);
  for (double y = 0; y <= 100; y += 10) add_m(&R, y, 0);    /* north 100 m */
  for (double x = 10; x <= 200; x += 10) add_m(&R, 100, x); /* then east 190 m */
  route_finish(&R);
  route_nav_t nav;
  locate_m(&R, 90, 0, ROUTE_NO_HINT, &nav); /* 10 m before the corner */
  /* 80 m ahead = 10 m north + 70 m east of the corner => target is (100, 70) */
  double la, lo;
  at(100, 70, LAT0, &la, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(3e-6, la, nav.target_lat);
  TEST_ASSERT_DOUBLE_WITHIN(3e-6, lo, nav.target_lon);
  TEST_ASSERT_FLOAT_WITHIN(1.0, atan2(70.0, 10.0) * 180.0 / M_PI, nav.bearing_deg);
}

void test_eastbound_route_uses_the_longitude_scale(void) {
  route_init(&R);
  const double lat = 60.0;
  for (double x = 0; x <= 1000; x += 10) {
    double la, lo;
    at(0, x, lat, &la, &lo);
    route_add(&R, la, lo);
  }
  route_finish(&R);
  TEST_ASSERT_FLOAT_WITHIN(2.0, 1000.0, route_length_m(&R));
  route_nav_t nav;
  double la, lo;
  at(15, 500, lat, &la, &lo);
  route_locate(&R, la, lo, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 15.0, nav.off_route_m);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 500.0, nav.along_m);
}

void test_hint_keeps_the_leg_on_an_out_and_back_route(void) {
  route_init(&R);
  for (double y = 0; y <= 1000; y += 10) add_m(&R, y, 0);      /* out: x = 0 */
  for (double y = 1000; y >= 0; y -= 10) add_m(&R, y, 10);     /* back: x = 10 */
  route_finish(&R);
  route_nav_t first, with_hint, without;
  locate_m(&R, 300, 0, ROUTE_NO_HINT, &first);
  TEST_ASSERT_TRUE(first.segment < 100);
  /* x = 7: the return leg is nearer (3 m vs 7 m) */
  locate_m(&R, 300, 7, ROUTE_NO_HINT, &without);
  TEST_ASSERT_TRUE(without.segment > 100);
  locate_m(&R, 300, 7, first.segment, &with_hint);
  TEST_ASSERT_TRUE(with_hint.segment < 100);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 7.0, with_hint.off_route_m);
}

void test_far_from_the_hint_the_whole_route_is_searched(void) {
  north_line(&R, 5000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 4000, 0, 0, &nav); /* hint says "start", we teleported */
  TEST_ASSERT_FLOAT_WITHIN(1.0, 4000.0, nav.along_m);
  TEST_ASSERT_FLOAT_WITHIN(0.5, 0.0, nav.off_route_m);
}

void test_out_of_range_hint_is_treated_as_none(void) {
  north_line(&R, 1000, 10, 0);
  route_nav_t nav;
  locate_m(&R, 500, 0, 9999, &nav);
  TEST_ASSERT_TRUE(nav.valid);
  TEST_ASSERT_FLOAT_WITHIN(1.0, 500.0, nav.along_m);
}

void test_locate_rejects_bad_input(void) {
  route_nav_t nav;
  route_init(&R);
  route_locate(&R, 49, 24, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FALSE(nav.valid); /* empty */
  add_m(&R, 0, 0);
  route_locate(&R, 49, 24, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FALSE(nav.valid); /* a single point is not a route */
  north_line(&R, 100, 10, 0);
  route_locate(&R, NAN, 24, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FALSE(nav.valid);
  route_locate(NULL, 49, 24, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_FALSE(nav.valid);
  route_locate(&R, 49, 24, ROUTE_NO_HINT, NULL); /* must not crash */
}

void test_duplicate_points_do_not_break_the_math(void) {
  route_init(&R);
  add_m(&R, 0, 0);
  add_m(&R, 0, 0);
  add_m(&R, 100, 0);
  route_finish(&R);
  route_nav_t nav;
  locate_m(&R, 50, 0, ROUTE_NO_HINT, &nav);
  TEST_ASSERT_TRUE(nav.valid);
  TEST_ASSERT_TRUE(isfinite(nav.bearing_deg) && isfinite(nav.along_m));
}

/* ---------- trail ---------- */

static trail_t T;

static void trail_m(double north_m) {
  double la, lo;
  at(north_m, 0, LAT0, &la, &lo);
  trail_add(&T, la, lo);
}

void test_trail_keeps_points_a_step_apart_in_order(void) {
  trail_init(&T);
  trail_m(0); trail_m(5); trail_m(10); trail_m(20); trail_m(21); trail_m(40);
  TEST_ASSERT_EQUAL_UINT16(3, T.count); /* 0, 20, 40 */
  double la, lo, e;
  TEST_ASSERT_TRUE(trail_get(&T, 0, &la, &lo));
  at(0, 0, LAT0, &e, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-7, e, la);
  TEST_ASSERT_TRUE(trail_get(&T, 2, &la, &lo));
  at(40, 0, LAT0, &e, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-7, e, la);
  TEST_ASSERT_FALSE(trail_get(&T, 3, &la, &lo));
}

void test_trail_forgets_the_oldest_when_full(void) {
  trail_init(&T);
  for (int i = 0; i < TRAIL_MAX_POINTS + 10; i++) trail_m(i * 20.0);
  TEST_ASSERT_EQUAL_UINT16(TRAIL_MAX_POINTS, T.count);
  double la, lo, e;
  trail_get(&T, 0, &la, &lo);
  at(10 * 20.0, 0, LAT0, &e, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-7, e, la); /* points 0..9 are gone */
  trail_get(&T, TRAIL_MAX_POINTS - 1, &la, &lo);
  at((TRAIL_MAX_POINTS + 9) * 20.0, 0, LAT0, &e, &lo);
  TEST_ASSERT_DOUBLE_WITHIN(2e-7, e, la);
}

void test_trail_rejects_bad_points_and_null(void) {
  trail_init(&T);
  trail_add(&T, NAN, 24);
  trail_add(&T, 49, 200);
  trail_add(NULL, 49, 24);
  TEST_ASSERT_EQUAL_UINT16(0, T.count);
  TEST_ASSERT_FALSE(trail_get(NULL, 0, NULL, NULL));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_straight_route_length_and_point_count);
  RUN_TEST(test_spacing_filter_drops_close_points_but_keeps_the_end);
  RUN_TEST(test_finish_does_not_duplicate_a_kept_last_point);
  RUN_TEST(test_invalid_points_are_ignored);
  RUN_TEST(test_thinning_keeps_any_long_track_inside_the_buffer);
  RUN_TEST(test_cumulative_distance_is_monotonic_after_thinning);
  RUN_TEST(test_position_beside_the_route);
  RUN_TEST(test_position_on_the_other_side_bears_east_of_north);
  RUN_TEST(test_before_the_start_projects_to_the_first_point);
  RUN_TEST(test_after_the_end_remaining_is_zero_and_target_is_the_end);
  RUN_TEST(test_target_near_the_end_is_clamped_to_the_last_point);
  RUN_TEST(test_corner_target_follows_the_route_not_a_straight_line);
  RUN_TEST(test_eastbound_route_uses_the_longitude_scale);
  RUN_TEST(test_hint_keeps_the_leg_on_an_out_and_back_route);
  RUN_TEST(test_far_from_the_hint_the_whole_route_is_searched);
  RUN_TEST(test_out_of_range_hint_is_treated_as_none);
  RUN_TEST(test_locate_rejects_bad_input);
  RUN_TEST(test_duplicate_points_do_not_break_the_math);
  RUN_TEST(test_trail_keeps_points_a_step_apart_in_order);
  RUN_TEST(test_trail_forgets_the_oldest_when_full);
  RUN_TEST(test_trail_rejects_bad_points_and_null);
  return UNITY_END();
}
