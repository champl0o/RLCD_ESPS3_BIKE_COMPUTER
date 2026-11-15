#include "route_sd.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gpx.h"
#include "sdcard.h"
#include <stdatomic.h>
#include <stdio.h>

#define ROUTE_TASK_STACK 4096
#define ROUTE_TASK_PRIO 3
#define READ_CHUNK 512

static const char *TAG = "route_sd";

enum { IDLE = 0, LOADING, READY };

static route_t route;
static atomic_int state = IDLE;
static route_sd_done_cb_t done_cb;

static void on_point(void *ctx, double lat, double lon) {
  route_add((route_t *)ctx, lat, lon);
}

static bool load(void) {
  FILE *f = fopen(ROUTE_SD_PATH, "rb");
  if (!f) {
    ESP_LOGI(TAG, "No %s", ROUTE_SD_PATH);
    return false;
  }

  route_init(&route);
  gpx_parser_t parser;
  gpx_init(&parser, on_point, &route);

  uint8_t chunk[READ_CHUNK];
  size_t n;
  while ((n = fread(chunk, 1, sizeof chunk, f)) > 0)
    gpx_feed(&parser, chunk, n);
  bool read_error = ferror(f) != 0;
  fclose(f);
  route_finish(&route);

  ESP_LOGI(TAG, "GPX: %u points read, %u rejected, route %u points (thinned %u times), %.1f km",
           parser.points, parser.rejected, route.n, route.thinned,
           (double)route_length_m(&route) / 1000.0);
  if (read_error) {
    ESP_LOGW(TAG, "Read error, route dropped");
    return false;
  }
  return route.n >= 2;
}

static void route_task(void *arg) {
  bool ok = load();
  /* the route is complete before the state flips: readers never see a half-built one */
  atomic_store(&state, ok ? READY : IDLE);
  if (done_cb)
    done_cb(ok);
  vTaskDelete(NULL);
}

void route_sd_start(route_sd_done_cb_t on_done) {
  int expected = IDLE;
  if (!sd_card_is_mounted() || !atomic_compare_exchange_strong(&state, &expected, LOADING))
    return;
  done_cb = on_done;
  if (xTaskCreate(route_task, "route_load", ROUTE_TASK_STACK, NULL, ROUTE_TASK_PRIO, NULL) != pdPASS) {
    ESP_LOGE(TAG, "Cannot start the route loader task");
    atomic_store(&state, IDLE);
  }
}

const route_t *route_sd_get(void) {
  return atomic_load(&state) == READY ? &route : NULL;
}
