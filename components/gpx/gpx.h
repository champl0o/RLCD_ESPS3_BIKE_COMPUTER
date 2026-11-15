#ifndef GPX_H
#define GPX_H

/* Streaming GPX reader: feed it the file in chunks of any size, it reports the
 * points of <trkpt> and <rtept> elements through a callback. No ESP-IDF, no
 * heap, memory use is fixed (one small tag buffer), so a track of any length
 * can be read from the SD card.
 *
 * The file is treated as hostile: a tag longer than GPX_TAG_MAX is skipped,
 * lat/lon must be finite and inside [-90,90]/[-180,180], anything else is only
 * counted in rejected. <wpt> is ignored on purpose: waypoints are not a route. */

#include <stddef.h>
#include <stdint.h>

#define GPX_TAG_MAX 255

typedef void (*gpx_point_cb_t)(void *ctx, double lat, double lon);

typedef enum {
  GPX_TEXT = 0, /* outside a tag */
  GPX_TAG,      /* collecting '<' ... '>' */
  GPX_COMMENT,  /* inside <!-- ... --> */
} gpx_state_t;

typedef struct {
  gpx_point_cb_t cb;
  void *ctx;
  gpx_state_t state;
  char tag[GPX_TAG_MAX + 1];
  size_t tag_len;
  int overflow;       /* the current tag did not fit: skip it */
  char tail[3];       /* last bytes seen in a comment, to find "-->" */
  unsigned points;    /* delivered to the callback */
  unsigned rejected;  /* trkpt/rtept with a missing or invalid lat/lon, or oversized tag */
} gpx_parser_t;

void gpx_init(gpx_parser_t *p, gpx_point_cb_t cb, void *ctx);
void gpx_feed(gpx_parser_t *p, const uint8_t *data, size_t len);

#endif
