/*
 * display.h - what is shown on the OLED. The main loop fills a Snap (snapshot of everything on
 * screen); display_refresh() renders it one 8-row page at a time (no 1 KB frame buffer) and sends
 * only the pages that changed.
 */
#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

#define TIME_SHOW_SECONDS   1      /* 1: HH:MM:SS (smaller), 0: HH:MM (bigger) */

enum { SCR_SPEED, SCR_TIME, SCR_ADJUST, SCR_TEMP };
enum { MSG_NONE, MSG_NO_DATA, MSG_CORRUPT, MSG_WAIT_FIX, MSG_WAIT_TIME };

typedef struct {
	uint8_t  screen, minimal, corrupt, dummy, fix, have_time, sats, msg;
	uint8_t  hh, mm, ss, mon, day, temp_ok;
	uint8_t  dst_auto, dst_on;   /* auto-DST enabled / currently in daylight time */
	uint8_t  temp_src, temp_err; /* TSRC_* of the sensor in use; last read result (DHT_E_* code, 255 = none yet) */
	uint16_t year;
	int16_t  speed;      /* stable integer km/h */
	int16_t  offset;     /* UTC offset shown, minutes (effective on TIME, standard on SET TIME) */
	int16_t  temp10;     /* temperature, 0.1 deg C */
	int16_t  hum10;      /* relative humidity, 0.1 % */
} Snap;

/* Draw the snapshot. Only pages whose pixels changed are sent; force = resend every page. */
void display_refresh(const Snap *s, uint8_t force);

#endif /* DISPLAY_H */
