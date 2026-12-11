/*
 * display.c - the screen layouts. Drawing and the OLED driver are in the PagedOLED library
 * (lib/PagedOLED), which renders 8 pixel rows (one page) at a time and sends only changed pages.
 */
#include "ui/display.h"
#include "PagedOLED.h"
#include "AutoTempSensor.h"
#include "drivers/gps_uart.h"

/* ---- tiny number formatting (no printf needed) ---- */
static char *put_uint(char *p, unsigned v)
{
	char t[6]; int n = 0;
	do { t[n++] = '0' + v % 10; v /= 10; } while (v);
	while (n) *p++ = t[--n];
	return p;
}
static char *put_2(char *p, unsigned v) { *p++ = '0' + (v / 10) % 10; *p++ = '0' + v % 10; return p; }
static char *put_tenths(char *p, int16_t v)
{
	if (v < 0) { *p++ = '-'; v = -v; }
	p = put_uint(p, (unsigned)(v / 10));
	*p++ = '.';
	*p++ = '0' + (v % 10);
	*p = 0;
	return p;
}

/* ------------------------------------------------------------------ */
/*  Screen drawing                                                     */
/* ------------------------------------------------------------------ */
static const char *msg_text(uint8_t m)
{
	switch (m) {
	case MSG_NO_DATA:   return "No data from GPS";
	case MSG_CORRUPT:   return "GPS data corrupt";
	case MSG_WAIT_FIX:  return "Waiting for fix";
	case MSG_WAIT_TIME: return "Waiting for time";
	default:            return "";
	}
}

static void draw_badge(void)           /* inverted "BAD DATA" in the header's left corner */
{
	gfx_box(0, 0, 66, 9, 1);
	gfx_text(1, 1, "BAD DATA", 1, 0);
}

static void draw_clock(const Snap *s, int y_sec, int y_min)
{
	char b[10], *p = b;
	p = put_2(p, s->hh); *p++ = ':'; p = put_2(p, s->mm);
#if TIME_SHOW_SECONDS
	*p++ = ':'; p = put_2(p, s->ss);
#endif
	*p = 0;
	gfx_text_centered(TIME_SHOW_SECONDS ? y_sec : y_min, b, TIME_SHOW_SECONDS ? 2 : 3, 1);
}

static void draw_snap(const void *ctx)                  /* called once per page by gfx_refresh() */
{
	const Snap *s = (const Snap *)ctx;
	char b[16], *p;

	if (s->screen == SCR_TEMP) {
		gfx_text(0, 0, temp_sensor_name(s->temp_src), 1, 1);
		if (s->temp_ok) {
			put_tenths(b, s->temp10);
			int scale = gfx_width(b, 3) <= 96 ? 3 : 2;
			int w = gfx_width(b, scale);
			int x0 = (GFX_WIDTH - (w + 22)) / 2;                   /* room for degree ring + 'C' */
			int y0 = (scale == 3) ? 16 : 20;
			gfx_text(x0, y0, b, scale, 1);
			int dx = x0 + w + 2;
			gfx_box(dx, y0, 4, 1, 1);
			gfx_box(dx, y0 + 3, 4, 1, 1);
			gfx_box(dx, y0, 1, 4, 1);
			gfx_box(dx + 3, y0, 1, 4, 1);
			gfx_text(dx + 6, y0, "C", 2, 1);

			if (s->temp_src != TSRC_DS18B20) {                   /* the DS18B20 has no humidity */
				p = b; *p++ = 'R'; *p++ = 'H'; *p++ = ' ';
				p = put_tenths(p, s->hum10);
				*p++ = '%'; *p = 0;
				gfx_text_centered(48, b, 1, 1);
			}
		} else {
			gfx_text_centered(20, "--.- C", 2, 1);
			gfx_text_centered(46, "Waiting for sensor", 1, 1);
		}
	} else if (s->screen == SCR_SPEED) {
		if (s->minimal) {                                    /* only the speed number */
			p = put_uint(b, (unsigned)s->speed); *p = 0;
			gfx_text_centered(12, b, 5, 1);
		} else {
			if (s->corrupt) draw_badge(); else gfx_text(0, 0, "SPEED", 1, 1);
			p = b; *p++ = 'S'; *p++ = 'A'; *p++ = 'T'; *p++ = ':'; p = put_uint(p, s->sats); *p = 0;
			gfx_text(GFX_WIDTH - gfx_width(b, 1), 0, b, 1, 1);
			if (s->fix) {                                    /* fix present, data corrupt */
				p = put_uint(b, (unsigned)s->speed); *p = 0;
				gfx_text((96 - gfx_width(b, 4)) / 2, 16, b, 4, 1);
				gfx_text(96, 40, "km/h", 1, 1);
			} else {
				gfx_text_centered(16, "--", 4, 1);
			}
			if (s->msg) gfx_text_centered(56, msg_text(s->msg), 1, 1);
		}
	} else if (s->minimal) {                                 /* only the time */
		draw_clock(s, 24, 20);
	} else {                                                 /* full time / adjust screen */
		int adj = (s->screen == SCR_ADJUST);
		if (s->corrupt && !adj) draw_badge(); else gfx_text(0, 0, adj ? "SET TIME" : "TIME", 1, 1);
		int a = s->offset < 0 ? -s->offset : s->offset;
		p = b; *p++ = s->offset < 0 ? '-' : '+'; p = put_uint(p, a / 60); *p++ = ':'; p = put_2(p, a % 60); *p = 0;
		gfx_text(GFX_WIDTH - gfx_width(b, 1), 0, b, 1, 1);
		if (s->have_time) {
			draw_clock(s, 20, 20);
			if (!adj) {
				char d[12], *q = d;
				q = put_uint(q, s->year); *q++ = '-'; q = put_2(q, s->mon); *q++ = '-'; q = put_2(q, s->day); *q = 0;
				gfx_text_centered(TIME_SHOW_SECONDS ? 42 : 46, d, 1, 1);
			}
		} else {
			gfx_text_centered(20, "--:--:--", 2, 1);
			if (!adj) gfx_text_centered(42, msg_text(MSG_WAIT_TIME), 1, 1);
		}
		if (adj) {
			gfx_text_centered(42, s->dst_auto ? "DST: AUTO" : "DST: OFF", 1, 1);
			gfx_text_centered(56, "K3+ K4- K2:DST", 1, 1);
		} else if (s->have_time && s->dst_auto) {
			gfx_text_centered(56, s->dst_on ? "DAYLIGHT SAVING" : "STANDARD TIME", 1, 1);
		}
	}
	if (s->dummy) gfx_text(88, 0, "DUMMY", 1, 1);
}

void display_refresh(const Snap *s, uint8_t force)
{
	gfx_refresh(draw_snap, s, force, gps_poll);         /* gps_poll between pages: keep draining GPS bytes */
}
