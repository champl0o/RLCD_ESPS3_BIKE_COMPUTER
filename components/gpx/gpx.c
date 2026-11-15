#include "gpx.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

void gpx_init(gpx_parser_t *p, gpx_point_cb_t cb, void *ctx) {
  memset(p, 0, sizeof *p);
  p->cb = cb;
  p->ctx = ctx;
}

/* Name of the element at the start of the tag without the namespace
 * ("gpx:trkpt" -> "trkpt"); returns 0 for closing tags, '?' and '!' tags. */
static const char *element_name(const char *tag, size_t *len) {
  const char *s = tag;
  if (!isalpha((unsigned char)*s) && *s != '_')
    return NULL;
  const char *e = s;
  while (*e && !isspace((unsigned char)*e) && *e != '/' && *e != '>')
    e++;
  const char *colon = memchr(s, ':', (size_t)(e - s));
  if (colon)
    s = colon + 1;
  *len = (size_t)(e - s);
  return s;
}

/* Finds attribute `name` in the tag and parses its value. The name must be
 * preceded by whitespace so that "xlat" is not taken for "lat". */
static int attr_double(const char *tag, const char *name, double *out) {
  size_t n = strlen(name);
  for (const char *p = tag; (p = strstr(p, name)) != NULL; p += n) {
    if (p == tag || !isspace((unsigned char)p[-1]))
      continue;
    const char *q = p + n;
    while (isspace((unsigned char)*q))
      q++;
    if (*q != '=')
      continue;
    q++;
    while (isspace((unsigned char)*q))
      q++;
    char quote = *q;
    if (quote != '"' && quote != '\'')
      return 0;
    q++;
    char *end;
    double v = strtod(q, &end);
    if (end == q || *end != quote || !isfinite(v))
      return 0;
    *out = v;
    return 1;
  }
  return 0;
}

static void handle_tag(gpx_parser_t *p) {
  size_t len;
  const char *name = element_name(p->tag, &len);
  if (!name)
    return;
  if (!((len == 5 && strncmp(name, "trkpt", 5) == 0) ||
        (len == 5 && strncmp(name, "rtept", 5) == 0)))
    return;

  double lat, lon;
  if (!attr_double(p->tag, "lat", &lat) || !attr_double(p->tag, "lon", &lon) ||
      lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
    p->rejected++;
    return;
  }
  p->points++;
  if (p->cb)
    p->cb(p->ctx, lat, lon);
}

void gpx_feed(gpx_parser_t *p, const uint8_t *data, size_t len) {
  if (!p || !data)
    return;
  for (size_t i = 0; i < len; i++) {
    char c = (char)data[i];
    switch (p->state) {
    case GPX_TEXT:
      if (c == '<') {
        p->state = GPX_TAG;
        p->tag_len = 0;
        p->overflow = 0;
      }
      break;
    case GPX_TAG:
      if (c == '>') {
        p->state = GPX_TEXT;
        if (p->overflow) {
          p->rejected++;
        } else {
          p->tag[p->tag_len] = '\0';
          handle_tag(p);
        }
        break;
      }
      if (p->tag_len < GPX_TAG_MAX)
        p->tag[p->tag_len++] = c;
      else
        p->overflow = 1;
      if (p->tag_len == 3 && memcmp(p->tag, "!--", 3) == 0) {
        p->state = GPX_COMMENT;
        memset(p->tail, 0, sizeof p->tail);
      }
      break;
    case GPX_COMMENT:
      p->tail[0] = p->tail[1];
      p->tail[1] = p->tail[2];
      p->tail[2] = c;
      if (p->tail[0] == '-' && p->tail[1] == '-' && p->tail[2] == '>')
        p->state = GPX_TEXT;
      break;
    }
  }
}
