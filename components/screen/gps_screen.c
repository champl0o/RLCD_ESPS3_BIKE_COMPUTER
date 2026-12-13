#include "gps_screen.h"
#include <stdio.h>

#define SNR_SCALE_MAX 50 /* dB-Hz at the top of the chart */

/* m:ss, or h:mm:ss after the first hour. */
static void format_duration(char *buf, size_t size, uint32_t s)
{
    if (s >= 3600)
        snprintf(buf, size, "%lu:%02lu:%02lu", (unsigned long)(s / 3600),
                 (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
    else
        snprintf(buf, size, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
}

static const char *fix_name(uint8_t fix_type)
{
    if (fix_type == 3)
        return "3D";
    if (fix_type == 2)
        return "2D";
    return "FIX";
}

/* "--" in front makes draw_row hatch the value: waiting / not valid yet. */
static void draw_receiver_rows(u8g2_t *u8g2, const screen_data_t *d, int top)
{
    const int row_h = 22;
    char buf[40], t[16];
    int n = 1;

    if (!d->nmea_alive)
        snprintf(buf, sizeof(buf), "-- NO DATA");
    else if (d->rmc_status == 'A')
        snprintf(buf, sizeof(buf), "%s (A, Q%u)", fix_name(d->fix_type), d->gga_quality);
    else
        snprintf(buf, sizeof(buf), "-- NO FIX (%c, Q%u)",
                 d->rmc_status ? d->rmc_status : '-', d->gga_quality);
    draw_row(u8g2, n++, "FIX", buf, top + 16);
    top += row_h;

    if (d->nmea_alive)
        snprintf(buf, sizeof(buf), "%u USED / %u SEEN", d->sats_used, d->sats_in_view);
    else
        snprintf(buf, sizeof(buf), "--");
    draw_row(u8g2, n++, "SATS", buf, top + 16);
    top += row_h;

    /* before the first fix: how long we have been waiting so far */
    format_duration(t, sizeof(t), d->ttff_known ? d->ttff_s : d->uptime_s);
    snprintf(buf, sizeof(buf), "%s%s", d->ttff_known ? "" : "-- ", t);
    draw_row(u8g2, n++, "TTFF", buf, top + 16);
    top += row_h;

    snprintf(buf, sizeof(buf), "%lu / %lu BAD", (unsigned long)d->nmea_ok,
             (unsigned long)d->nmea_bad);
    draw_row(u8g2, n++, "NMEA", buf, top + 16);
}

/* One bar per satellite in GSV order. Solid: used in the fix; hatched: tracked
 * but not used; a flat stub: in view, no signal. SNR on top, PRN below. */
static void draw_snr_chart(u8g2_t *u8g2, const screen_data_t *d, int x0, int x1,
                           int y_top, int y_bot)
{
    const int chart_h = y_bot - y_top;
    const int slot_w = (x1 - x0) / SCREEN_GPS_SATS;
    const int bar_w = slot_w - 6;
    const int y_ok = y_bot - UI_GPS_SNR_OK * chart_h / SNR_SCALE_MAX;
    char buf[8];

    u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
    u8g2_DrawStr(u8g2, 10, y_top + 6, "50");
    u8g2_DrawStr(u8g2, 10, y_ok + 3, "30");
    u8g2_DrawStr(u8g2, 15, y_bot, "0");
    u8g2_DrawHLine(u8g2, x0, y_bot, x1 - x0);
    /* below this line a cold start hardly gets the orbit data */
    for (int x = x0; x < x1; x += 3)
        u8g2_DrawPixel(u8g2, x, y_ok);

    if (d->sat_count == 0)
    {
        u8g2_SetFont(u8g2, u8g2_font_helvB10_tr);
        draw_hatched_value(u8g2, "NO SATELLITES", x0, x1, (y_top + y_bot) / 2 + 5, 30);
        return;
    }

    for (int i = 0; i < d->sat_count && i < SCREEN_GPS_SATS; i++)
    {
        const int cx = x0 + i * slot_w + slot_w / 2;
        const int bx = cx - bar_w / 2;
        int snr = d->sat_snr[i];
        if (snr > SNR_SCALE_MAX)
            snr = SNR_SCALE_MAX;

        if (snr <= 0)
            u8g2_DrawFrame(u8g2, bx, y_bot - 3, bar_w, 3);
        else
        {
            int h = snr * chart_h / SNR_SCALE_MAX;
            if (h < 3)
                h = 3;
            if (d->sat_used[i])
                u8g2_DrawBox(u8g2, bx, y_bot - h, bar_w, h);
            else
            {
                u8g2_DrawFrame(u8g2, bx, y_bot - h, bar_w, h);
                draw_hatch(u8g2, bx + 1, y_bot - h + 1, bar_w - 2, h - 2);
            }
            snprintf(buf, sizeof(buf), "%d", d->sat_snr[i]);
            draw_centered(u8g2, buf, cx, y_bot - h - 2);
        }

        snprintf(buf, sizeof(buf), "%02u", d->sat_prn[i]);
        draw_centered(u8g2, buf, cx, y_bot + 10);
    }
}

/* Verdict in words, the number behind it and the legend of the bars. */
static void draw_verdict(u8g2_t *u8g2, const screen_data_t *d, int y)
{
    const int W = u8g2_GetDisplayWidth(u8g2);
    const int top = ui_gps_top_snr(d->sat_snr, d->sat_count);
    char buf[32];

    u8g2_SetFont(u8g2, u8g2_font_helvB10_tr);
    u8g2_DrawStr(u8g2, 10, y, ui_gps_signal_text(ui_gps_signal(d->nmea_alive, top)));

    u8g2_SetFont(u8g2, u8g2_font_5x7_tr);
    snprintf(buf, sizeof(buf), "TOP%d AVG %d dB-Hz", UI_GPS_TOP_SATS, top);
    u8g2_DrawStr(u8g2, 10, y + 16, buf);

    int x = W - 10 - u8g2_GetStrWidth(u8g2, "USED") - 12 - u8g2_GetStrWidth(u8g2, "SEEN") - 16;
    u8g2_DrawBox(u8g2, x, y + 9, 7, 7);
    x += 10;
    u8g2_DrawStr(u8g2, x, y + 16, "USED");
    x += u8g2_GetStrWidth(u8g2, "USED") + 6;
    u8g2_DrawFrame(u8g2, x, y + 9, 7, 7);
    draw_hatch(u8g2, x + 1, y + 10, 5, 5);
    u8g2_DrawStr(u8g2, x + 10, y + 16, "SEEN");
}

void draw_gps_screen(u8g2_t *u8g2, const screen_data_t *d)
{
    const int W = u8g2_GetDisplayWidth(u8g2);
    const int H = u8g2_GetDisplayHeight(u8g2);
    int top = 36;

    u8g2_ClearBuffer(u8g2);
    draw_status_bar(u8g2, d);

    draw_group_label(u8g2, "RECEIVER", top);
    top += 14;
    draw_receiver_rows(u8g2, d, top);
    top += 4 * 22 + 4;

    draw_group_label(u8g2, "SIGNAL dB-Hz", top);
    top += 14;
    draw_snr_chart(u8g2, d, 30, W - 10, top + 8, H - 82);

    draw_verdict(u8g2, d, H - 54);

    draw_bottom_strip(u8g2, d, SCREEN_GPS);
}
