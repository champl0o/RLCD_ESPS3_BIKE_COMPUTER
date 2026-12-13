#pragma once

#include "helper.h"
#include "screen.h"

/* Receiver diagnostics: fix status, counters, time to first fix and the SNR
 * of every satellite in view. Useful exactly when there is no fix. */
void draw_gps_screen(u8g2_t *u8g2, const screen_data_t *d);
