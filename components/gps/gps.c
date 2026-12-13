#include "esp_timer.h"
#include "gps.h"

static const char *TAG = "gps";

#define GPS_STALE_US (3 * 1000000LL) /* no RMC for this long: fix is lost */
#define GPS_DIAG_LOG_US (10 * 1000000LL)

static uint8_t gps_data[UART_BUFFER_SIZE];
static int gps_data_len;

static gps_cb_t gps_callback = NULL;
static gps_data_t current_gps_data = {0};
static int64_t last_rmc_us;

/* diag is written only by gps_task; diag_shared is the copy other tasks read. */
static gps_diag_t diag;
static gps_diag_t diag_shared;
static portMUX_TYPE diag_lock = portMUX_INITIALIZER_UNLOCKED;

/* $GPGSV comes in several messages: collect them, publish after the last. */
static gps_sat_t gsv_sats[GPS_MAX_SATS];
static int gsv_count;
static nmea_gsa_t last_gsa;

static void nullify_current_gps_data(void);

static esp_err_t raw_gps_data(void) {
  gps_data_len = uart_read_bytes(UART_NUM, gps_data, UART_BUFFER_SIZE - 1,
                                 pdMS_TO_TICKS(50));
  if (gps_data_len <= 0) {
    gps_data_len = 0;
    return ESP_FAIL;
  }

  gps_data[gps_data_len] = '\0';
  return ESP_OK;
}

static void apply_gga(const nmea_gga_t *g) {
  diag.gga_quality = g->fix_quality;
  if (g->fix_quality == 0)
    return;
  current_gps_data.satellites = g->satellites;
  current_gps_data.hdop = g->hdop;
}

static void apply_rmc(const nmea_rmc_t *r, gps_cb_t cb) {
  last_rmc_us = esp_timer_get_time(); /* the receiver is alive, fix or not */
  diag.rmc_status = r->fix ? 'A' : 'V';
  if (r->fix && diag.first_fix_us == 0)
    diag.first_fix_us = last_rmc_us;

  if (!r->fix) {
    nullify_current_gps_data();
    if (cb)
      cb(&current_gps_data);
    return;
  }
  if (!r->time_valid)
    return;

  current_gps_data.lat = r->lat_deg;
  current_gps_data.lon = r->lon_deg;
  current_gps_data.speed_kmh = r->speed_kmh;
  current_gps_data.course_valid = r->course_valid;
  current_gps_data.course_deg = r->course_deg;
  current_gps_data.hh = r->hh;
  current_gps_data.mm = r->mm;
  current_gps_data.ss = r->ss;
  current_gps_data.day = r->day;
  current_gps_data.month = r->month;
  current_gps_data.year = r->year % 100;
  current_gps_data.valid = true;

  if (cb)
    cb(&current_gps_data);
}

static bool prn_used(uint8_t prn) {
  for (int i = 0; i < last_gsa.used_count; i++)
    if (last_gsa.used_prn[i] == prn)
      return true;
  return false;
}

static void mark_used_sats(void) {
  for (int i = 0; i < diag.sat_count; i++)
    diag.sats[i].used = prn_used(diag.sats[i].prn);
}

static void apply_gsa(const nmea_gsa_t *g) {
  last_gsa = *g;
  diag.fix_type = g->fix_type;
  diag.sats_used = g->used_count;
  mark_used_sats();
}

static void apply_gsv(const nmea_gsv_t *g) {
  if (g->msg_num == 1)
    gsv_count = 0;
  for (int i = 0; i < g->count && gsv_count < GPS_MAX_SATS; i++) {
    gsv_sats[gsv_count].prn = g->sats[i].prn;
    gsv_sats[gsv_count].snr = g->sats[i].snr;
    gsv_count++;
  }
  if (g->msg_num != g->total_msgs)
    return;

  diag.sats_in_view = g->sats_in_view;
  diag.sat_count = gsv_count;
  memcpy(diag.sats, gsv_sats, sizeof(gsv_sats[0]) * gsv_count);
  mark_used_sats();
}

static void handle_line(const char *line, gps_cb_t cb) {
  nmea_rmc_t rmc;
  nmea_gga_t gga;
  nmea_gsa_t gsa;
  nmea_gsv_t gsv;
  if (nmea_parse_rmc(line, &rmc))
    apply_rmc(&rmc, cb);
  else if (nmea_parse_gga(line, &gga))
    apply_gga(&gga);
  else if (nmea_parse_gsv(line, &gsv))
    apply_gsv(&gsv);
  else if (nmea_parse_gsa(line, &gsa))
    apply_gsa(&gsa);
}

/* Counts good and broken sentences. A sentence cut at the end of a read also
 * lands in checksum_errors: it is lost all the same. */
static bool count_line(const char *line) {
  if (!nmea_checksum_ok(line)) {
    diag.checksum_errors++;
    return false;
  }
  diag.sentences_ok++;
  diag.last_rx_us = esp_timer_get_time();
  return true;
}

static void publish_diag(void) {
  taskENTER_CRITICAL(&diag_lock);
  diag_shared = diag;
  taskEXIT_CRITICAL(&diag_lock);
}

static void parse_gps_data(gps_cb_t cb) {
  char *buf = (char *)gps_data;

  char *line;
  while ((line = strsep(&buf, "\n"))) {
    if (line[0] == '$' && count_line(line))
      handle_line(line, cb);
  }
  publish_diag();
}

esp_err_t gps_init(void) {
  uart_config_t cfg = {
      .baud_rate = 9600,
      .data_bits = UART_DATA_8_BITS,
      .parity = UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
      .source_clk = UART_SCLK_DEFAULT,
  };
  ESP_ERROR_CHECK(uart_param_config(UART_NUM, &cfg));
  ESP_ERROR_CHECK(uart_set_pin(UART_NUM, TX_PIN, RX_PIN, UART_PIN_NO_CHANGE,
                               UART_PIN_NO_CHANGE));
  ESP_ERROR_CHECK(
      uart_driver_install(UART_NUM, UART_BUFFER_SIZE, 0, 0, NULL, 0));
  return ESP_OK;
}

int gps_poll(gps_cb_t cb) {
  if (raw_gps_data() != ESP_OK)
    return 0;

  // ESP_LOGI(TAG, "GPS data: %.*s", gps_data_len, gps_data);

  parse_gps_data(cb);
  return gps_data_len;
}

/* A silent receiver (cable off, module reset) must not keep the last fix on
 * screen forever, so drop it and tell the app once. */
static void expire_if_stale(gps_cb_t cb) {
  if (!current_gps_data.valid)
    return;
  if (esp_timer_get_time() - last_rmc_us < GPS_STALE_US)
    return;

  ESP_LOGW(TAG, "No GPS data for %d s, fix lost",
           (int)(GPS_STALE_US / 1000000LL));
  nullify_current_gps_data();
  if (cb)
    cb(&current_gps_data);
}

/* One line every GPS_DIAG_LOG_US, e.g.
 * "rmc=V gga=0 fix=1 view=9 used=0 ok=812 bad=3 ttff=- | 02:38* 05:-- 13:22" */
static void log_diag(void) {
  static int64_t next_log_us;
  const int64_t now = esp_timer_get_time();
  if (now < next_log_us)
    return;
  next_log_us = now + GPS_DIAG_LOG_US;

  char sats[GPS_MAX_SATS * 7 + 1];
  int len = 0;
  sats[0] = '\0';
  for (int i = 0; i < diag.sat_count; i++) {
    const gps_sat_t *s = &diag.sats[i];
    char snr[4] = "--";
    if (s->snr >= 0)
      snprintf(snr, sizeof(snr), "%02d", s->snr);
    len += snprintf(sats + len, sizeof(sats) - len, " %02u:%s%s", s->prn, snr,
                    s->used ? "*" : "");
  }

  char ttff[12] = "-";
  if (diag.first_fix_us)
    snprintf(ttff, sizeof(ttff), "%lds", (long)(diag.first_fix_us / 1000000LL));

  ESP_LOGI(TAG, "rmc=%c gga=%u fix=%u view=%u used=%u ok=%lu bad=%lu ttff=%s |%s",
           diag.rmc_status ? diag.rmc_status : '-', diag.gga_quality,
           diag.fix_type, diag.sats_in_view, diag.sats_used,
           (unsigned long)diag.sentences_ok,
           (unsigned long)diag.checksum_errors, ttff, sats);
}

static void gps_task(void *arg) {
  gps_cb_t cb = (gps_cb_t)arg;

  while (1) {
    gps_poll(cb);
    expire_if_stale(cb);
    log_diag();
  }
}

esp_err_t gps_start(gps_cb_t cb) {
  gps_init();

  if (cb == NULL)
    return ESP_ERR_INVALID_ARG;

  gps_callback = cb;

  xTaskCreate(gps_task, "gps_task", 4096, (void *)cb, 5, NULL);

  return ESP_OK;
}

gps_data_t gps_get(void) { return current_gps_data; }

void gps_get_diag(gps_diag_t *out) {
  taskENTER_CRITICAL(&diag_lock);
  *out = diag_shared;
  taskEXIT_CRITICAL(&diag_lock);
  out->alive = out->sentences_ok > 0 &&
               esp_timer_get_time() - out->last_rx_us < GPS_STALE_US;
}

static void nullify_current_gps_data(void) {
  current_gps_data.valid = false;
  current_gps_data.lat = 0;
  current_gps_data.lon = 0;
  current_gps_data.satellites = 0;
  current_gps_data.hdop = 0;
  current_gps_data.speed_kmh = 0;
  current_gps_data.hh = 0;
  current_gps_data.mm = 0;
  current_gps_data.ss = 0;
  current_gps_data.day = 0;
  current_gps_data.month = 0;
  current_gps_data.year = 0;
}
