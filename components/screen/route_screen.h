#pragma once

#include "helper.h"
#include "route.h"
#include "screen.h"

/* The planned route (route.gpx from the SD card): the whole line with our place on it,
 * how far to go, how far off the line we are and an arrow to the way ahead. */
/* The route comes from a callback (the screen knows nothing about the SD card). */
void route_screen_init(const route_t *(*route)(void));

void draw_route_screen(u8g2_t *u8g2, const screen_data_t *d);
