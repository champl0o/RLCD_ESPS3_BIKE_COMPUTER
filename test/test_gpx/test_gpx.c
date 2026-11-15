#include "../../components/gpx/gpx.c"
#include "unity.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

typedef struct {
  double lat[64], lon[64];
  int n;
} pts_t;

static void on_point(void *ctx, double lat, double lon) {
  pts_t *p = ctx;
  if (p->n < 64) {
    p->lat[p->n] = lat;
    p->lon[p->n] = lon;
  }
  p->n++;
}

static void parse_whole(gpx_parser_t *g, pts_t *p, const char *s) {
  memset(p, 0, sizeof *p);
  gpx_init(g, on_point, p);
  gpx_feed(g, (const uint8_t *)s, strlen(s));
}

#define GPX_HEAD "<?xml version=\"1.0\"?><gpx version=\"1.1\" creator=\"x\">"

void test_track_points_are_read_in_order(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p, GPX_HEAD
    "<trk><trkseg>"
    "<trkpt lat=\"49.8397\" lon=\"24.0297\"><ele>300</ele></trkpt>"
    "<trkpt lat=\"49.8400\" lon=\"24.0300\"/>"
    "</trkseg></trk></gpx>");
  TEST_ASSERT_EQUAL_INT(2, p.n);
  TEST_ASSERT_EQUAL_UINT(2, g.points);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 49.8397, p.lat[0]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 24.0297, p.lon[0]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 49.8400, p.lat[1]);
}

void test_route_points_are_read_but_waypoints_are_not(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p, GPX_HEAD
    "<wpt lat=\"10\" lon=\"10\"><name>cafe</name></wpt>"
    "<rte><rtept lat=\"49.1\" lon=\"24.1\"/><rtept lat=\"49.2\" lon=\"24.2\"/></rte></gpx>");
  TEST_ASSERT_EQUAL_INT(2, p.n);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 49.1, p.lat[0]);
}

void test_attribute_order_quotes_and_spaces_do_not_matter(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p,
    "<trkpt lon='24.5'   lat = '49.5'>"
    "<trkpt\nlat=\"-33.86\"\tlon=\"-151.2\">");
  TEST_ASSERT_EQUAL_INT(2, p.n);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 49.5, p.lat[0]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 24.5, p.lon[0]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, -33.86, p.lat[1]);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, -151.2, p.lon[1]);
}

void test_namespace_prefix_is_accepted(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p, "<g:trkpt lat=\"1\" lon=\"2\"/>");
  TEST_ASSERT_EQUAL_INT(1, p.n);
}

void test_attribute_name_must_stand_alone(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p, "<trkpt xlat=\"49\" lon=\"24\"/>");
  TEST_ASSERT_EQUAL_INT(0, p.n);
  TEST_ASSERT_EQUAL_UINT(1, g.rejected);
}

void test_elements_with_similar_names_are_ignored(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p,
    "<trkptx lat=\"1\" lon=\"2\"/><trk lat=\"1\" lon=\"2\"/></trkpt><trkpts lat=\"1\" lon=\"2\">");
  TEST_ASSERT_EQUAL_INT(0, p.n);
  TEST_ASSERT_EQUAL_UINT(0, g.rejected);
}

void test_missing_or_bad_coordinates_are_rejected_and_counted(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p,
    "<trkpt lat=\"49\"/>"                 /* no lon */
    "<trkpt lat=\"abc\" lon=\"24\"/>"     /* not a number */
    "<trkpt lat=\"91\" lon=\"24\"/>"      /* out of range */
    "<trkpt lat=\"49\" lon=\"181\"/>"
    "<trkpt lat=\"nan\" lon=\"24\"/>"
    "<trkpt lat=\"inf\" lon=\"24\"/>"
    "<trkpt lat=\"49\" lon=\"24x\"/>"     /* trailing junk */
    "<trkpt lat=49 lon=24/>"              /* unquoted */
    "<trkpt lat=\"49\" lon=\"24/>"        /* unterminated value */
    "<trkpt lat=\"50\" lon=\"25\"/>");    /* the only good one */
  TEST_ASSERT_EQUAL_INT(1, p.n);
  TEST_ASSERT_EQUAL_UINT(9, g.rejected);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 50.0, p.lat[0]);
}

void test_boundary_coordinates_are_accepted(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p,
    "<trkpt lat=\"90\" lon=\"180\"/><trkpt lat=\"-90\" lon=\"-180\"/>");
  TEST_ASSERT_EQUAL_INT(2, p.n);
}

void test_comment_hides_points_and_its_gt_does_not_end_it(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p,
    "<!-- a > b <trkpt lat=\"1\" lon=\"2\"/> -->"
    "<trkpt lat=\"3\" lon=\"4\"/>");
  TEST_ASSERT_EQUAL_INT(1, p.n);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 3.0, p.lat[0]);
}

void test_unterminated_comment_swallows_the_rest_without_crash(void) {
  gpx_parser_t g; pts_t p;
  parse_whole(&g, &p, "<!-- never closed <trkpt lat=\"1\" lon=\"2\"/>");
  TEST_ASSERT_EQUAL_INT(0, p.n);
}

void test_oversized_tag_is_skipped_and_parsing_recovers(void) {
  gpx_parser_t g; pts_t p;
  static char big[GPX_TAG_MAX * 3];
  strcpy(big, "<trkpt lat=\"1\" lon=\"2\" junk=\"");
  size_t n = strlen(big);
  memset(big + n, 'x', GPX_TAG_MAX * 2);
  strcpy(big + n + GPX_TAG_MAX * 2, "\"/><trkpt lat=\"5\" lon=\"6\"/>");
  parse_whole(&g, &p, big);
  TEST_ASSERT_EQUAL_INT(1, p.n);
  TEST_ASSERT_EQUAL_UINT(1, g.rejected);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 5.0, p.lat[0]);
}

void test_every_chunk_split_gives_the_same_result(void) {
  const char *s = GPX_HEAD "<!-- c --><trk><trkseg>"
    "<trkpt lat=\"49.1\" lon=\"24.1\"><ele>1</ele></trkpt>"
    "<trkpt lat=\"49.2\" lon=\"24.2\"/></trkseg></trk></gpx>";
  size_t len = strlen(s);
  for (size_t cut = 0; cut <= len; cut++) {
    gpx_parser_t g; pts_t p;
    memset(&p, 0, sizeof p);
    gpx_init(&g, on_point, &p);
    gpx_feed(&g, (const uint8_t *)s, cut);
    gpx_feed(&g, (const uint8_t *)s + cut, len - cut);
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, p.n, "points lost at a chunk boundary");
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 49.2, p.lat[1]);
  }
}

void test_byte_at_a_time_feed(void) {
  const char *s = "<trkpt lat=\"1.5\" lon=\"2.5\"/><trkpt lat=\"3.5\" lon=\"4.5\"/>";
  gpx_parser_t g; pts_t p;
  memset(&p, 0, sizeof p);
  gpx_init(&g, on_point, &p);
  for (size_t i = 0; s[i]; i++) gpx_feed(&g, (const uint8_t *)s + i, 1);
  TEST_ASSERT_EQUAL_INT(2, p.n);
}

void test_binary_garbage_does_not_crash_or_report_points(void) {
  gpx_parser_t g; pts_t p;
  memset(&p, 0, sizeof p);
  gpx_init(&g, on_point, &p);
  uint8_t junk[512];
  unsigned x = 12345;
  for (size_t i = 0; i < sizeof junk; i++) { x = x * 1103515245u + 12345u; junk[i] = (uint8_t)(x >> 16); }
  gpx_feed(&g, junk, sizeof junk);
  TEST_ASSERT_EQUAL_INT(0, p.n);
}

void test_null_inputs_are_ignored(void) {
  gpx_parser_t g;
  gpx_init(&g, NULL, NULL);
  gpx_feed(NULL, (const uint8_t *)"x", 1);
  gpx_feed(&g, NULL, 5);
  const char *s = "<trkpt lat=\"1\" lon=\"2\"/>";
  gpx_feed(&g, (const uint8_t *)s, strlen(s)); /* NULL callback is allowed */
  TEST_ASSERT_EQUAL_UINT(1, g.points);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_track_points_are_read_in_order);
  RUN_TEST(test_route_points_are_read_but_waypoints_are_not);
  RUN_TEST(test_attribute_order_quotes_and_spaces_do_not_matter);
  RUN_TEST(test_namespace_prefix_is_accepted);
  RUN_TEST(test_attribute_name_must_stand_alone);
  RUN_TEST(test_elements_with_similar_names_are_ignored);
  RUN_TEST(test_missing_or_bad_coordinates_are_rejected_and_counted);
  RUN_TEST(test_boundary_coordinates_are_accepted);
  RUN_TEST(test_comment_hides_points_and_its_gt_does_not_end_it);
  RUN_TEST(test_unterminated_comment_swallows_the_rest_without_crash);
  RUN_TEST(test_oversized_tag_is_skipped_and_parsing_recovers);
  RUN_TEST(test_every_chunk_split_gives_the_same_result);
  RUN_TEST(test_byte_at_a_time_feed);
  RUN_TEST(test_binary_garbage_does_not_crash_or_report_points);
  RUN_TEST(test_null_inputs_are_ignored);
  return UNITY_END();
}
