/*
 * gps_core.h - hardware independent part of the GPS speedometer
 *   - NMEA parser (RMC + GGA), integer only (no floats: the CH32V003 has no FPU)
 *   - speed filter (median -> smoothing -> standing detection -> stable digit)
 *   - calendar maths
 *   - tiny page-based renderer (the OLED is drawn 8 rows at a time, so no 1 KB frame buffer)
 *
 * Everything here is plain C so it can also be tested on a PC.
 */
#ifndef GPS_CORE_H
#define GPS_CORE_H

#include <stdint.h>
#include <string.h>
#include "font8x8_ascii.h"

/* ------------------------------------------------------------------ */
/*  Settings                                                           */
/* ------------------------------------------------------------------ */
#define GPS_STALE_MS        3000   /* RMC older than this = no fix            */
#define TIME_STALE_MS       5000   /* date/time older than this = no time     */
#define TIME_SHOW_SECONDS   1      /* 1: HH:MM:SS (smaller), 0: HH:MM (bigger) */

/* Speed filter. Speeds are in units of 0.1 km/h. */
#define SPEED_MEDIAN_N      5      /* median of the last N raw readings        */
#define SPEED_ALPHA_SLOW    35     /* smoothing %, below SPEED_FAST            */
#define SPEED_ALPHA_FAST    60     /* smoothing %, above SPEED_FAST            */
#define SPEED_FAST          150    /* 15.0 km/h                                */
#define SPEED_STOP          20     /* 2.0 km/h: median below = standing        */
#define SPEED_GO            30     /* 3.0 km/h: smoothed above = moving        */
#define SPEED_STOP_COUNT    3      /* consecutive readings to declare standing */
#define SPEED_GO_COUNT      2      /* consecutive readings to declare moving   */
#define SPEED_DIGIT_HYST    7      /* 0.7 km/h: shown digit changes after this */

/* ------------------------------------------------------------------ */
/*  Calendar maths (days since 1970-01-01, proleptic Gregorian)        */
/* ------------------------------------------------------------------ */
static int32_t days_from_civil(int y, int m, int d)
{
	y -= (m <= 2);
	int era = y / 400;
	int yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int32_t)era * 146097 + doe - 719468;
}

static void civil_from_days(int32_t z, int *y, int *m, int *d)
{
	z += 719468;
	int era = z / 146097;
	int doe = z - era * 146097;
	int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}

/* ------------------------------------------------------------------ */
/*  NMEA parser                                                        */
/* ------------------------------------------------------------------ */
typedef struct {
	/* RMC */
	uint8_t  rmc_valid;       /* status 'A' in the last RMC                */
	int16_t  speed_dkmh;      /* last speed from an 'A' RMC, 0.1 km/h      */
	uint8_t  speed_new;       /* set when speed_dkmh is a new reading      */
	uint32_t epoch;           /* UTC seconds since 1970 from the last RMC  */
	uint8_t  have_time;       /* epoch is valid                            */
	uint32_t valid_ms;        /* millis of last RMC with status 'A'        */
	uint32_t time_ms;         /* millis when epoch was last updated        */
	/* GGA */
	uint8_t  sats;
	int16_t  hdop10;          /* HDOP x10, -1 = n/a                        */
	/* sentence statistics (for debugging) */
	uint32_t passed, failed;
	uint32_t last_gga, last_rmc, last_gsv;   /* millis of last seen, 0 = never */
} GpsData;

static GpsData gps;

static char    nmea[84];
static uint8_t nlen, nstate, nxor, nchk;     /* nstate: 0 idle, 1 body, 2 hex1, 3 hex2 */

static uint8_t hexval(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	return 0xFF;
}

/* "12.34" -> 1234 (hundredths). Empty / garbage -> -1 */
static int32_t parse_dec100(const char *s)
{
	if (!s || !*s) return -1;
	int32_t v = 0;
	while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
	v *= 100;
	if (*s == '.') {
		s++;
		if (*s >= '0' && *s <= '9') { v += (*s++ - '0') * 10; }
		if (*s >= '0' && *s <= '9') { v += (*s++ - '0'); }
	}
	return v;
}

static int two_digits(const char *s)
{
	if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return -1;
	return (s[0] - '0') * 10 + (s[1] - '0');
}

static void nmea_parse(uint32_t now)
{
	char *f[16];
	int nf = 0;
	f[nf++] = nmea;
	for (char *p = nmea; *p; p++) {
		if (*p == ',') {
			*p = 0;
			if (nf < 16) f[nf++] = p + 1;
		}
	}
	if (strlen(nmea) < 5) return;
	const char *type = nmea + 2;             /* after the 2-letter talker id */

	if (!memcmp(type, "RMC", 3) && nf >= 10) {
		gps.last_rmc = now ? now : 1;
		/* date + time are valid even before the receiver has a position fix */
		int hh = two_digits(f[1]), mi = two_digits(f[1] + 2), ss = 0;
		if (hh >= 0 && mi >= 0 && f[1][4]) ss = two_digits(f[1] + 4);
		int dd = f[9][0] ? two_digits(f[9]) : -1;
		int mo = f[9][0] ? two_digits(f[9] + 2) : -1;
		int yy = f[9][0] ? two_digits(f[9] + 4) : -1;
		if (hh >= 0 && mi >= 0 && ss >= 0 && dd > 0 && mo > 0 && yy >= 0 && 2000 + yy >= 2020) {
			gps.epoch = (uint32_t)days_from_civil(2000 + yy, mo, dd) * 86400u
			          + (uint32_t)hh * 3600u + (uint32_t)mi * 60u + (uint32_t)ss;
			gps.have_time = 1;
			gps.time_ms = now;
		}
		gps.rmc_valid = (f[2][0] == 'A');
		if (gps.rmc_valid) {
			int32_t kn100 = parse_dec100(f[7]);
			if (kn100 >= 0) {
				gps.speed_dkmh = (int16_t)(kn100 * 1852 / 10000);   /* knots -> 0.1 km/h */
				gps.speed_new = 1;
			}
			gps.valid_ms = now ? now : 1;
		}
	} else if (!memcmp(type, "GGA", 3) && nf >= 9) {
		gps.last_gga = now ? now : 1;
		gps.sats = (f[7][0] >= '0' && f[7][0] <= '9') ? (uint8_t)(parse_dec100(f[7]) / 100) : 0;
		int32_t h = parse_dec100(f[8]);
		gps.hdop10 = (h >= 0) ? (int16_t)(h / 10) : -1;
	} else if (!memcmp(type, "GSV", 3)) {
		gps.last_gsv = now ? now : 1;
	}
}

/* Feed one received byte. */
static void nmea_feed(char c, uint32_t now)
{
	if (c == '$') { nlen = 0; nxor = 0; nstate = 1; return; }
	switch (nstate) {
	case 1:
		if (c == '*') { nmea[nlen] = 0; nstate = 2; }
		else if (c == '\r' || c == '\n' || nlen >= sizeof(nmea) - 1) { nstate = 0; gps.failed++; }
		else { nmea[nlen++] = c; nxor ^= (uint8_t)c; }
		break;
	case 2:
		nchk = hexval(c);
		nstate = 3;
		break;
	case 3: {
		uint8_t lo = hexval(c);
		nstate = 0;
		if (nchk != 0xFF && lo != 0xFF && (uint8_t)((nchk << 4) | lo) == nxor) {
			gps.passed++;
			nmea_parse(now);
		} else {
			gps.failed++;
		}
		break;
	}
	default:
		break;
	}
}

static int gps_fix(uint32_t now)
{
	return gps.rmc_valid && gps.valid_ms && (now - gps.valid_ms) < GPS_STALE_MS;
}

static int gps_time_ok(uint32_t now)
{
	return gps.have_time && (now - gps.time_ms) < TIME_STALE_MS;
}

/* ------------------------------------------------------------------ */
/*  Speed filter                                                       */
/* ------------------------------------------------------------------ */
typedef struct {
	int16_t buf[SPEED_MEDIAN_N];
	uint8_t count, idx, low_run, high_run, standing;
	int16_t raw, smooth, out, shown_dkmh;   /* 0.1 km/h */
	int16_t shown;                          /* stable integer km/h */
} SpeedFilter;

static SpeedFilter filt;

static void filter_reset(void)
{
	memset(&filt, 0, sizeof filt);
	filt.standing = 1;
}

static void filter_add(int16_t r)
{
	filt.raw = r;
	filt.buf[filt.idx] = r;
	filt.idx = (filt.idx + 1) % SPEED_MEDIAN_N;
	if (filt.count < SPEED_MEDIAN_N) filt.count++;

	int16_t tmp[SPEED_MEDIAN_N] = {0};
	for (int i = 0; i < filt.count; i++) tmp[i] = filt.buf[i];
	for (int i = 1; i < filt.count; i++) {            /* insertion sort */
		int16_t x = tmp[i];
		int j = i - 1;
		while (j >= 0 && tmp[j] > x) { tmp[j + 1] = tmp[j]; j--; }
		tmp[j + 1] = x;
	}
	int16_t med = tmp[filt.count / 2];

	int alpha = (med > SPEED_FAST) ? SPEED_ALPHA_FAST : SPEED_ALPHA_SLOW;
	if (filt.count == 1) filt.smooth = med;
	else filt.smooth += (int16_t)(((int)med - filt.smooth) * alpha / 100);

	if (filt.standing) {
		if (filt.smooth > SPEED_GO) {
			if (++filt.high_run >= SPEED_GO_COUNT) { filt.standing = 0; filt.high_run = 0; }
		} else filt.high_run = 0;
	} else {
		if (med < SPEED_STOP) {
			if (++filt.low_run >= SPEED_STOP_COUNT) { filt.standing = 1; filt.low_run = 0; filt.smooth = 0; }
		} else filt.low_run = 0;
	}

	if (filt.standing) { filt.out = 0; filt.shown_dkmh = 0; filt.shown = 0; }
	else {
		filt.out = filt.smooth;
		int d = (int)filt.out - filt.shown_dkmh;
		if (d < 0) d = -d;
		if (d >= SPEED_DIGIT_HYST || filt.shown == 0) {
			filt.shown_dkmh = filt.out;
			filt.shown = (filt.out + 5) / 10;
		}
	}
}

/* ------------------------------------------------------------------ */
/*  Page renderer: the screen is drawn one 8-row page at a time        */
/* ------------------------------------------------------------------ */
static uint8_t pg_buf[128];
static int     pg_y0;                     /* first pixel row of the current page */

static void gfx_box(int x, int y, int w, int h, int color)
{
	int lo = y > pg_y0 ? y : pg_y0;
	int hi = (y + h) < (pg_y0 + 8) ? (y + h) : (pg_y0 + 8);
	if (lo >= hi) return;
	uint8_t mask = (uint8_t)(((1u << (hi - lo)) - 1u) << (lo - pg_y0));
	for (int xx = x; xx < x + w; xx++) {
		if (xx < 0 || xx >= 128) continue;
		if (color) pg_buf[xx] |= mask; else pg_buf[xx] &= (uint8_t)~mask;
	}
}

static int gfx_advance(char ch, int scale) { return (ch == ':' ? 4 : 8) * scale; }

static int gfx_width(const char *s, int scale)
{
	int w = 0;
	while (*s) w += gfx_advance(*s++, scale);
	return w;
}

/* Text with the 8x8 font scaled up by an integer factor. Colons are drawn narrow. */
static void gfx_text(int x, int y, const char *s, int scale, int color)
{
	for (; *s; s++) {
		unsigned char ch = (unsigned char)*s;
		int adv = gfx_advance(ch, scale);
		if (ch < 32 || ch > 126) ch = '?';
		const uint8_t *g = &font8x8[(ch - 32) * 8];
		int gx = x - (ch == ':' ? scale : 0);
		for (int r = 0; r < 8; r++) {
			int ys = y + r * scale, ye = ys + scale;
			if (ye <= pg_y0 || ys >= pg_y0 + 8) continue;
			uint8_t bits = g[r];
			if (!bits) continue;
			for (int c = 0; c < 8; c++)
				if (bits & (0x80 >> c))
					gfx_box(gx + c * scale, ys, scale, scale, color);
		}
		x += adv;
	}
}

static void gfx_text_centered(int y, const char *s, int scale, int color)
{
	gfx_text((128 - gfx_width(s, scale)) / 2, y, s, scale, color);
}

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
/*  Screen snapshot + drawing                                          */
/* ------------------------------------------------------------------ */
enum { SCR_SPEED, SCR_TIME, SCR_ADJUST, SCR_TEMP };
enum { TSRC_NONE, TSRC_DHT11, TSRC_DHT22, TSRC_DS18B20 };   /* temperature sensor type */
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

static void draw_snap(const Snap *s)
{
	char b[16], *p;

	if (s->screen == SCR_TEMP) {
		static const char *const TSRC_NAME[] = { "TEMP", "DHT11", "DHT22", "DS18B20" };
		gfx_text(0, 0, TSRC_NAME[s->temp_src & 3], 1, 1);
		if (s->temp_ok) {
			put_tenths(b, s->temp10);
			int scale = gfx_width(b, 3) <= 96 ? 3 : 2;
			int w = gfx_width(b, scale);
			int x0 = (128 - (w + 22)) / 2;                   /* room for degree ring + 'C' */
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
			gfx_text(128 - gfx_width(b, 1), 0, b, 1, 1);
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
		gfx_text(128 - gfx_width(b, 1), 0, b, 1, 1);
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

#endif /* GPS_CORE_H */