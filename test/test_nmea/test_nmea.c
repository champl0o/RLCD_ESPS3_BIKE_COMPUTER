#include "../../components/nmea/nmea.c"
#include "unity.h"
#include <string.h>

/* Canonical NMEA examples with recomputed checksums. */
#define RMC_FIX                                                                \
  "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A"
#define RMC_VOID "$GPRMC,123519,V,,,,,,,230394,,*33"
#define RMC_SW "$GPRMC,010203,A,3351.500,S,15112.000,W,000.0,000.0,010125,,*12"
#define RMC_NO_TIME "$GPRMC,,A,4807.038,N,01131.000,E,010.0,,,,*30"
#define RMC_NO_LAT "$GPRMC,123519,A,,N,01131.000,E,010.0,084.4,230394,,*0A"
#define GGA_GOOD "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47"
#define GGA_BAD_HDOP                                                           \
  "$GPGGA,123519,4807.038,N,01131.000,E,1,03,5.2,545.4,M,46.9,M,,*42"
#define GGA_NO_FIX "$GPGGA,123519,,,,,0,00,99.9,,M,,M,,*7C"
#define GSV_FIRST                                                              \
  "$GPGSV,2,1,05,02,45,120,38,05,30,200,,13,10,050,22,15,70,300,41*73"
#define GSV_LAST "$GPGSV,2,2,05,29,05,330,17*44"
/* NMEA 4.10 adds a signal ID after the last satellite. */
#define GSV_LAST_SIGNAL_ID "$GPGSV,2,2,05,29,05,330,17,1*59"
#define GSV_NONE "$GPGSV,1,1,00*79"
#define GSA_3D "$GPGSA,A,3,02,15,13,,,,,,,,,,2.1,1.2,1.7*30"
#define GSA_NO_FIX "$GPGSA,A,1,,,,,,,,,,,,,99.99,99.99,99.99*30"
#define GN_RMC                                                                 \
  "$GNRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*74"

void setUp(void) {}

void tearDown(void) {}

void test_checksum_accepts_canonical_sentence(void) {
  TEST_ASSERT_TRUE(nmea_checksum_ok(RMC_FIX));
}

void test_checksum_accepts_lowercase_hex(void) {
  TEST_ASSERT_TRUE(nmea_checksum_ok(
      "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6a"));
}

void test_checksum_rejects_wrong_digit(void) {
  TEST_ASSERT_FALSE(nmea_checksum_ok(
      "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6B"));
}

void test_checksum_rejects_corrupted_payload(void) {
  TEST_ASSERT_FALSE(nmea_checksum_ok(
      "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230395,003.1,W*6A"));
}

void test_checksum_rejects_missing_star_and_bad_input(void) {
  TEST_ASSERT_FALSE(nmea_checksum_ok("$GPRMC,123519,A"));
  TEST_ASSERT_FALSE(nmea_checksum_ok("GPRMC,123519,A*00"));
  TEST_ASSERT_FALSE(nmea_checksum_ok("$GPRMC,123519*"));
  TEST_ASSERT_FALSE(nmea_checksum_ok(""));
  TEST_ASSERT_FALSE(nmea_checksum_ok(NULL));
}

void test_rmc_with_fix_parses_position_time_and_speed(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_FIX, &r));
  TEST_ASSERT_TRUE(r.fix);
  TEST_ASSERT_TRUE(r.time_valid);
  TEST_ASSERT_DOUBLE_WITHIN(1e-4, 48.1173, r.lat_deg);
  TEST_ASSERT_DOUBLE_WITHIN(1e-4, 11.516667, r.lon_deg);
  TEST_ASSERT_FLOAT_WITHIN(0.05, 41.48, r.speed_kmh); /* 22.4 kn × 1.852 */
  TEST_ASSERT_EQUAL_UINT8(12, r.hh);
  TEST_ASSERT_EQUAL_UINT8(35, r.mm);
  TEST_ASSERT_EQUAL_UINT8(19, r.ss);
  TEST_ASSERT_EQUAL_UINT8(23, r.day);
  TEST_ASSERT_EQUAL_UINT8(3, r.month);
  TEST_ASSERT_EQUAL_UINT16(2094, r.year);
}

void test_rmc_void_has_no_fix_but_keeps_date_and_time(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_VOID, &r));
  TEST_ASSERT_FALSE(r.fix);
  TEST_ASSERT_TRUE(r.time_valid);
  TEST_ASSERT_EQUAL_UINT8(12, r.hh);
}

void test_rmc_south_and_west_are_negative(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_SW, &r));
  TEST_ASSERT_DOUBLE_WITHIN(1e-4, -33.858333, r.lat_deg);
  TEST_ASSERT_DOUBLE_WITHIN(1e-4, -151.2, r.lon_deg);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0.0, r.speed_kmh);
  TEST_ASSERT_EQUAL_UINT16(2025, r.year);
}

void test_rmc_without_time_is_still_a_fix_but_time_is_invalid(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_NO_TIME, &r));
  TEST_ASSERT_TRUE(r.fix);
  TEST_ASSERT_FALSE(r.time_valid);
}

void test_rmc_fix_without_latitude_is_rejected(void) {
  nmea_rmc_t r;
  TEST_ASSERT_FALSE(nmea_parse_rmc(RMC_NO_LAT, &r));
}

void test_rmc_rejects_bad_input_and_leaves_output_untouched(void) {
  nmea_rmc_t r = {.lat_deg = 1.5};
  TEST_ASSERT_FALSE(nmea_parse_rmc(
      "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*00",
      &r));
  TEST_ASSERT_FALSE(nmea_parse_rmc(GGA_GOOD, &r)); /* a foreign sentence type */
  TEST_ASSERT_FALSE(nmea_parse_rmc("$GPRMC,123519,A,4807.038", &r));
  TEST_ASSERT_FALSE(nmea_parse_rmc(NULL, &r));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1.5, r.lat_deg);
}

void test_rmc_course_is_parsed_in_degrees(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_FIX, &r));
  TEST_ASSERT_TRUE(r.course_valid);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 84.4, r.course_deg);
}

void test_rmc_course_zero_is_valid_north_but_empty_is_unknown(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,000.0,230394,003.1,W*62", &r));
  TEST_ASSERT_TRUE(r.course_valid);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0.0, r.course_deg);
  TEST_ASSERT_TRUE(nmea_parse_rmc(RMC_NO_TIME, &r)); /* empty course field */
  TEST_ASSERT_FALSE(r.course_valid);
}

void test_rmc_course_out_of_range_or_garbage_is_invalid(void) {
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,359.9,230394,003.1,W*64", &r));
  TEST_ASSERT_FLOAT_WITHIN(0.01, 359.9, r.course_deg);
  TEST_ASSERT_TRUE(r.course_valid);
  TEST_ASSERT_TRUE(nmea_parse_rmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,360.0,230394,003.1,W*67", &r));
  TEST_ASSERT_FALSE(r.course_valid);
  TEST_ASSERT_TRUE(nmea_parse_rmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,abc,230394,003.1,W*2C", &r));
  TEST_ASSERT_FALSE(r.course_valid);
  TEST_ASSERT_TRUE(nmea_parse_rmc("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,-5.0,230394,003.1,W*4A", &r));
  TEST_ASSERT_FALSE(r.course_valid);
}

void test_rmc_rejects_overlong_line(void) {
  char line[200];
  memset(line, 'A', sizeof(line) - 1);
  line[sizeof(line) - 1] = '\0';
  memcpy(line, "$GPRMC,", 7);
  nmea_rmc_t r;
  TEST_ASSERT_FALSE(nmea_parse_rmc(line, &r));
}

void test_gga_good_hdop_is_a_fix(void) {
  nmea_gga_t g;
  TEST_ASSERT_TRUE(nmea_parse_gga(GGA_GOOD, &g));
  TEST_ASSERT_TRUE(g.fix);
  TEST_ASSERT_EQUAL_UINT8(1, g.fix_quality);
  TEST_ASSERT_EQUAL_UINT8(8, g.satellites);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0.9, g.hdop);
}

void test_gga_high_hdop_is_not_a_fix(void) {
  nmea_gga_t g;
  TEST_ASSERT_TRUE(nmea_parse_gga(GGA_BAD_HDOP, &g));
  TEST_ASSERT_FALSE(g.fix);
  TEST_ASSERT_EQUAL_UINT8(3, g.satellites);
}

void test_gga_without_fix_reports_quality_zero(void) {
  nmea_gga_t g;
  TEST_ASSERT_TRUE(nmea_parse_gga(GGA_NO_FIX, &g));
  TEST_ASSERT_EQUAL_UINT8(0, g.fix_quality);
  TEST_ASSERT_EQUAL_UINT8(0, g.satellites);
}

void test_gga_rejects_bad_input(void) {
  nmea_gga_t g;
  TEST_ASSERT_FALSE(nmea_parse_gga(RMC_FIX, &g));
  TEST_ASSERT_FALSE(nmea_parse_gga(NULL, &g));
  TEST_ASSERT_FALSE(nmea_parse_gga(
      "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*00",
      &g));
}

/* Known limit: we accept only the talker "GP". Receivers with several systems
 * (GLONASS, Galileo) send "$GN...", we ignore them for now. */
void test_gn_talker_is_accepted(void) {
  TEST_IGNORE_MESSAGE("known limitation: only $GPRMC/$GPGGA are parsed");
  nmea_rmc_t r;
  TEST_ASSERT_TRUE(nmea_parse_rmc(GN_RMC, &r));
}

void test_gsv_reads_four_satellites_and_empty_snr_is_not_tracked(void) {
  nmea_gsv_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsv(GSV_FIRST, &g));
  TEST_ASSERT_EQUAL_UINT8(2, g.total_msgs);
  TEST_ASSERT_EQUAL_UINT8(1, g.msg_num);
  TEST_ASSERT_EQUAL_UINT8(5, g.sats_in_view);
  TEST_ASSERT_EQUAL_UINT8(4, g.count);
  TEST_ASSERT_EQUAL_UINT8(2, g.sats[0].prn);
  TEST_ASSERT_EQUAL_INT8(38, g.sats[0].snr);
  TEST_ASSERT_EQUAL_UINT8(5, g.sats[1].prn);
  TEST_ASSERT_EQUAL_INT8(-1, g.sats[1].snr);
  TEST_ASSERT_EQUAL_UINT8(15, g.sats[3].prn);
  TEST_ASSERT_EQUAL_INT8(41, g.sats[3].snr);
}

void test_gsv_last_message_holds_only_the_rest(void) {
  nmea_gsv_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsv(GSV_LAST, &g));
  TEST_ASSERT_EQUAL_UINT8(2, g.msg_num);
  TEST_ASSERT_EQUAL_UINT8(1, g.count);
  TEST_ASSERT_EQUAL_UINT8(29, g.sats[0].prn);
  TEST_ASSERT_EQUAL_INT8(17, g.sats[0].snr);
}

void test_gsv_signal_id_is_not_taken_for_a_satellite(void) {
  nmea_gsv_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsv(GSV_LAST_SIGNAL_ID, &g));
  TEST_ASSERT_EQUAL_UINT8(1, g.count);
}

void test_gsv_with_no_satellites_in_view(void) {
  nmea_gsv_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsv(GSV_NONE, &g));
  TEST_ASSERT_EQUAL_UINT8(0, g.sats_in_view);
  TEST_ASSERT_EQUAL_UINT8(0, g.count);
}

void test_gsv_rejects_bad_input(void) {
  nmea_gsv_t g;
  TEST_ASSERT_FALSE(nmea_parse_gsv(RMC_FIX, &g));
  TEST_ASSERT_FALSE(nmea_parse_gsv(NULL, &g));
  TEST_ASSERT_FALSE(nmea_parse_gsv("$GPGSV,2,2,05,29,05,330,17*00", &g));
}

void test_gsa_lists_satellites_used_in_the_fix(void) {
  nmea_gsa_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsa(GSA_3D, &g));
  TEST_ASSERT_EQUAL_UINT8(3, g.fix_type);
  TEST_ASSERT_EQUAL_UINT8(3, g.used_count);
  TEST_ASSERT_EQUAL_UINT8(2, g.used_prn[0]);
  TEST_ASSERT_EQUAL_UINT8(15, g.used_prn[1]);
  TEST_ASSERT_EQUAL_UINT8(13, g.used_prn[2]);
}

void test_gsa_without_fix_uses_nothing(void) {
  nmea_gsa_t g;
  TEST_ASSERT_TRUE(nmea_parse_gsa(GSA_NO_FIX, &g));
  TEST_ASSERT_EQUAL_UINT8(1, g.fix_type);
  TEST_ASSERT_EQUAL_UINT8(0, g.used_count);
}

void test_gsa_rejects_bad_input(void) {
  nmea_gsa_t g;
  TEST_ASSERT_FALSE(nmea_parse_gsa(GSV_FIRST, &g));
  TEST_ASSERT_FALSE(nmea_parse_gsa(NULL, &g));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_checksum_accepts_canonical_sentence);
  RUN_TEST(test_checksum_accepts_lowercase_hex);
  RUN_TEST(test_checksum_rejects_wrong_digit);
  RUN_TEST(test_checksum_rejects_corrupted_payload);
  RUN_TEST(test_checksum_rejects_missing_star_and_bad_input);
  RUN_TEST(test_rmc_with_fix_parses_position_time_and_speed);
  RUN_TEST(test_rmc_void_has_no_fix_but_keeps_date_and_time);
  RUN_TEST(test_rmc_south_and_west_are_negative);
  RUN_TEST(test_rmc_without_time_is_still_a_fix_but_time_is_invalid);
  RUN_TEST(test_rmc_fix_without_latitude_is_rejected);
  RUN_TEST(test_rmc_rejects_bad_input_and_leaves_output_untouched);
  RUN_TEST(test_rmc_rejects_overlong_line);
  RUN_TEST(test_rmc_course_is_parsed_in_degrees);
  RUN_TEST(test_rmc_course_zero_is_valid_north_but_empty_is_unknown);
  RUN_TEST(test_rmc_course_out_of_range_or_garbage_is_invalid);
  RUN_TEST(test_gga_good_hdop_is_a_fix);
  RUN_TEST(test_gga_high_hdop_is_not_a_fix);
  RUN_TEST(test_gga_without_fix_reports_quality_zero);
  RUN_TEST(test_gga_rejects_bad_input);
  RUN_TEST(test_gn_talker_is_accepted);
  RUN_TEST(test_gsv_reads_four_satellites_and_empty_snr_is_not_tracked);
  RUN_TEST(test_gsv_last_message_holds_only_the_rest);
  RUN_TEST(test_gsv_signal_id_is_not_taken_for_a_satellite);
  RUN_TEST(test_gsv_with_no_satellites_in_view);
  RUN_TEST(test_gsv_rejects_bad_input);
  RUN_TEST(test_gsa_lists_satellites_used_in_the_fix);
  RUN_TEST(test_gsa_without_fix_uses_nothing);
  RUN_TEST(test_gsa_rejects_bad_input);
  return UNITY_END();
}
