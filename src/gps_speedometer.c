/*
 * GPS speedometer + clock for the CH32V003F4P6 (ch32v003fun)
 * GPS  : ATGM336H, NMEA 9600 baud (USART1)
 * OLED : SSD1306 128x64, I2C (bit-banged, push-pull so no pull-ups needed), drawn page by page
 *
 * Wiring (CH32V003F4P6, TSSOP-20)
 *   GPS TX  -> PD6 (USART1 RX)     GPS RX -> PD5 (USART1 TX)
 *   OLED SDA-> PC1                 OLED SCL -> PC2
 *   K1..K4  -> PC3, PC4, PC5, PC6  (other side of each key to GND)
 *   TEMP    -> PD4  (DHT11 / DHT22 / DS18B20 data pin, type detected automatically)
 *              DS18B20 needs VDD (not parasite power) and a 4.7k pull-up from DATA to 3.3V
 *   PD1 is SWIO (programming / debug) - keep it free.  PD7 is NRST by default.
 *
 * Keys
 *   K1            : speed screen
 *   K2            : local time screen
 *   K2 long press : enter / leave time-adjust mode (saves on leave)
 *   K3 / K4       : increment / decrement the STANDARD UTC offset in time-adjust mode
 *                   (30 min steps, hold to repeat)
 *   K2 short      : in time-adjust mode, toggle automatic Australian daylight saving
 *   K4            : temperature screen (outside time-adjust mode)
 *
 * Daylight saving
 *   The stored offset is the STANDARD-time offset (Adelaide = +9:30). With auto-DST on, one hour is
 *   added from the first Sunday of October 02:00 standard time until the first Sunday of April
 *   02:00 standard time (SA, NSW, VIC, TAS, ACT rule). Switch it off for QLD, WA, NT.
 *
 * Display
 *   Good fix + clean data: only the speed number, or only the time.
 *   Fix lost / data corrupt: the full screen (titles, satellites, messages) returns.
 *
 * Source layout
 *   gps_speedometer.c          application: screens, keys handling, dummy test mode, debug console, main()
 *   drivers/gps_uart.c         GPS UART (USART1 interrupt + ring buffer) feeding lib/NmeaGps
 *   drivers/oled_port.c        I2C pin hooks for lib/PagedOLED
 *   drivers/temp_sensor_port.c pin hooks for lib/AutoTempSensor (DHT11/22, DS18B20)
 *   ui/display.c               screen layouts, drawn with lib/PagedOLED
 *   ui/keys.c                  debounced keys, long press, auto-repeat
 *   system/settings.c          UTC offset, auto-DST, flash storage
 *   system/timebase.c          millis() from SysTick
 *   config/config.h            pins and build options (DEBUG_CONSOLE)
 * Libraries (lib/): NmeaGps (NMEA parser, speed filter, calendar), PagedOLED (SSD1306 + renderer +
 * font), AutoTempSensor (temperature sensors)
 *
 * Debug (silent by default). The CH32V003 has no USB, so the console runs over the
 * programming wire: connect a WCH-LinkE and run   minichlink -T
 * then type  debug  + Enter.   Commands: status raw baud txtest restore dummy help exit
 */

#include "ch32fun.h"
#include <stdio.h>
#include <string.h>
#include "config/config.h"
#include "system/timebase.h"
#include "ui/keys.h"
#include "drivers/gps_uart.h"
#include "ui/display.h"
#include "NmeaGps.h"                /* lib/NmeaGps: NMEA parser, speed filter, calendar */
#include "PagedOLED.h"              /* lib/PagedOLED: SSD1306 driver + page renderer   */
#include "system/settings.h"
#include "AutoTempSensor.h"         /* lib/AutoTempSensor: DHT11 / DHT22 / DS18B20 */

#define DISPLAY_MS        100
#define FULL_REFRESH_MS   10000     /* safety net: resend the whole screen this often */

#if DEBUG_CONSOLE
static uint8_t debug_mode;
#endif

/* ------------------------------------------------------------------ */
/*  Dummy test data (debug mode: "dummy")                              */
/* ------------------------------------------------------------------ */
typedef struct { char sys[4]; uint8_t prn, elev; uint16_t az; uint8_t snr, used; } DummySat;
static const DummySat DUMMY_SATS[] = {
	{"GPS",  5, 62, 123, 44, 1}, {"GPS", 13, 48, 251, 41, 1}, {"GPS", 15, 35,  67, 38, 1},
	{"GPS", 20, 22, 310, 33, 1}, {"GPS", 29, 71, 190, 46, 1}, {"GPS", 31, 15,  20, 27, 0},
	{"BDS",  6, 55,  95, 42, 1}, {"BDS",  9, 30, 210, 36, 1}, {"BDS", 21, 12, 340, 24, 0},
};
#define NUM_DUMMY (sizeof DUMMY_SATS / sizeof DUMMY_SATS[0])
#define DUMMY_CYCLE_MS 40000u
#define DUMMY_MAX      1100            /* 110.0 km/h */

static uint8_t  dummy_active;
static uint32_t dummy_start, dummy_base_epoch, rng = 12345;

static int dummy_sats_used(void)
{
	int n = 0;
	for (unsigned i = 0; i < NUM_DUMMY; i++) n += DUMMY_SATS[i].used;
	return n;
}

/* Simulated RAW speed: ~8 s standing, then a sweep up and back, with +/-2 km/h jitter. */
static int16_t dummy_raw(uint32_t now)
{
	uint32_t ph = (now - dummy_start) % DUMMY_CYCLE_MS;
	int32_t truth = 0;
	if (ph >= DUMMY_CYCLE_MS / 5) {
		uint32_t span = DUMMY_CYCLE_MS * 4 / 5, half = span / 2, p = ph - DUMMY_CYCLE_MS / 5;
		uint32_t t = p < half ? p : span - p;
		truth = (int32_t)(t * DUMMY_MAX / half);
	}
	rng = rng * 1664525u + 1013904223u;
	int32_t r = truth + (int32_t)((rng >> 16) % 401u) - 200;
	return (int16_t)(r < 0 ? 0 : r);
}

static void set_dummy(uint8_t on)
{
	if (on == dummy_active) return;
	dummy_active = on;
	filter_reset();
	if (on) {
		dummy_start = millis();
		dummy_base_epoch = (uint32_t)days_from_civil(2026, 11, 25) * 86400u + 3 * 3600u;
	}
}

static void poll_dht(uint32_t now)
{
	if (dummy_active) return;
	temp_sensor_update(now);
}

/* ------------------------------------------------------------------ */
/*  Application state                                                  */
/* ------------------------------------------------------------------ */
static uint8_t screen = SCR_TEMP;          /* boot page: temperature + humidity (K1 = speed) */

static void poll_speed(uint32_t now)
{
	static uint32_t last_dummy;
	if (dummy_active) {
		if (now - last_dummy >= 1000) { last_dummy = now; filter_add(dummy_raw(now)); }
		return;
	}
	gps_speed_update(now);                                /* NmeaGps: fix check + speed filter */
}

static uint8_t status_msg(uint32_t now)
{
	if (rx_chars == 0 || now - last_rx_ms > 3000) return MSG_NO_DATA;
	if (data_corrupt || ((gps.passed - passed_base) == 0 && rx_chars > 50)) return MSG_CORRUPT;
	return MSG_WAIT_FIX;
}

static void build_snap(Snap *s, uint32_t now)
{
	memset(s, 0, sizeof *s);
	int fix, time_ok, sats;
	uint32_t epoch;
	if (dummy_active) {
		fix = 1; time_ok = 1; sats = dummy_sats_used();
		epoch = dummy_base_epoch + (now - dummy_start) / 1000;
	} else {
		fix = gps_fix(now); time_ok = gps_time_ok(now); sats = gps.sats; epoch = gps.epoch;
	}
	uint8_t corrupt = data_corrupt && !dummy_active;

	s->screen = screen;
	s->corrupt = corrupt;
	s->dummy = dummy_active && screen != SCR_ADJUST;
	s->fix = (uint8_t)fix;
	s->sats = (uint8_t)sats;
	s->dst_auto = dst_auto;
	s->dst_on   = dst_auto && time_ok && au_dst_active(epoch);
	s->offset   = (int16_t)(screen == SCR_ADJUST ? offset_min : effective_offset(epoch));
	s->speed = filt.shown;
	if (dummy_active) {
		s->temp_ok = 1;
		s->temp_src = TSRC_DHT22;
		s->temp10 = 245;
		s->hum10 = 520;
	} else {
		s->temp_ok = dht_ok;
		s->temp_src = dht_ok ? temp_src_cur : TSRC_NONE;
		s->temp_err = dht_err_last;
		s->temp10 = dht_temp10;
		s->hum10 = dht_hum10;
	}

	if (time_ok) {
		uint32_t e = epoch + (uint32_t)(int32_t)(effective_offset(epoch) * 60);
		int y, m, d;
		civil_from_days((int32_t)(e / 86400u), &y, &m, &d);
		s->have_time = 1;
		time_of_day(e, &s->hh, &s->mm, &s->ss);
		s->year = (uint16_t)y; s->mon = (uint8_t)m; s->day = (uint8_t)d;
	}
	if (screen == SCR_SPEED)      s->minimal = fix && !corrupt;
	else if (screen == SCR_TIME)  s->minimal = time_ok && fix && !corrupt;

	if (screen == SCR_SPEED && !fix) s->msg = status_msg(now);
}

#if DEBUG_CONSOLE
/* ------------------------------------------------------------------ */
/*  Debug console (over the SWIO programming wire, minichlink -T)      */
/* ------------------------------------------------------------------ */
static char cmd_buf[12];
static uint8_t cmd_len;
static volatile uint8_t cmd_ready;

void handle_debug_input(int numbytes, uint8_t *data)    /* called from poll_input() */
{
	for (int i = 0; i < numbytes; i++) {
		char c = (char)data[i];
		if (c == '\r' || c == '\n') { if (cmd_len && !cmd_ready) { cmd_buf[cmd_len] = 0; cmd_ready = 1; } }
		else if (c != ' ' && cmd_len < sizeof cmd_buf - 1 && !cmd_ready) {
			cmd_buf[cmd_len++] = (c >= 'A' && c <= 'Z') ? c + 32 : c;
		}
	}
}

static void print_age(const char *name, uint32_t t)
{
	if (!t) printf("  %s: never\n", name);
	else    printf("  %s: %u ms ago\n", name, (unsigned)(millis() - t));
}

static void print_dk(int v) { printf("%d.%d", v / 10, v % 10); }

#if DEBUG_CONSOLE >= 2
static void print_dummy_sats(void)
{
	printf("-- DUMMY satellites (simulated) --\n Sys   PRN  Elev  Azim  SNR  Used\n");
	for (unsigned i = 0; i < NUM_DUMMY; i++) {
		const DummySat *d = &DUMMY_SATS[i];
		printf(" %s %4d %5d %5d %4d  %s\n", d->sys, d->prn, d->elev, d->az, d->snr, d->used ? "yes" : "no");
	}
	printf("Used in fix: %d of %d\n", dummy_sats_used(), (int)NUM_DUMMY);
}

#else
#define print_dummy_sats() ((void)0)
#endif

static void print_dht(void)
{
	printf("Temp sensor (PD4): %s | %s\n",
	       sens_kind == SENS_DS18B20 ? "DS18B20" : sens_kind == SENS_DHT ? "DHT" : "not detected",
	       temp_sensor_err_text());
	if (sens_kind == SENS_DS18B20)
		printf("  ROM %x %x %x %x %x %x %x %x\n",
		       ds_rom[0], ds_rom[1], ds_rom[2], ds_rom[3], ds_rom[4], ds_rom[5], ds_rom[6], ds_rom[7]);
	else
		printf("  raw %x %x %x %x %x (%d bits)\n", dht_raw[0], dht_raw[1], dht_raw[2], dht_raw[3], dht_raw[4], dht_bits);
	if (dht_last_ok) {
		printf("  last good: %d.%d C", dht_temp10 / 10, (dht_temp10 < 0 ? -dht_temp10 : dht_temp10) % 10);
		if (temp_src_cur != TSRC_DS18B20) printf(", %d.%d %%RH", dht_hum10 / 10, dht_hum10 % 10);
		printf("%s\n", dht_ok ? "" : " (stale)");
	}
}

static void print_status(void)
{
	uint32_t now = millis();
	uint32_t passed = gps.passed - passed_base, failed = gps.failed - failed_base;

	printf("\n== GPS debug ==\nUART1: RX=PD6 (GPS TX) TX=PD5 (GPS RX) @ %u baud\n", (unsigned)BAUDS[baud_idx]);
	printf("Chars received: %u (non-printable %u)", (unsigned)rx_chars, (unsigned)rx_bad);
	if (rx_chars) printf(", last %u ms ago", (unsigned)(now - last_rx_ms));
	printf("\nNMEA checksums: %u OK, %u failed | OLED BAD DATA flag: %s\n",
	       (unsigned)passed, (unsigned)failed, data_corrupt ? "ON" : "off");
	print_age("GGA", gps.last_gga); print_age("RMC", gps.last_rmc); print_age("GSV", gps.last_gsv);

	printf("OLED: %s at I2C addr 0x%x, %u bytes not acknowledged\n",
	       oled_ok ? "found" : "NOT FOUND (check SDA=PC1 SCL=PC2, power, GND)", oled_addr >> 1, (unsigned)i2c_nacks);
	print_dht();
	printf("Real GPS fix: %s | sats used: %d | HDOP: ", gps_fix(now) ? "YES" : "no", gps.sats);
	if (gps.hdop10 >= 0) { print_dk(gps.hdop10); printf("\n"); } else printf("n/a\n");
	printf("Speed filter: raw "); print_dk(filt.raw);
	printf(" -> filtered "); print_dk(filt.out);
	printf(" -> shown %d km/h (%s)\n", filt.shown, filt.standing ? "standing" : "moving");
	if (gps.have_time) {
		int y, m, d;
		uint8_t hh, mi, ss;
		civil_from_days((int32_t)(gps.epoch / 86400u), &y, &m, &d);
		time_of_day(gps.epoch, &hh, &mi, &ss);
		printf("UTC: %d-%d-%d %d:%d:%d\n", y, m, d, hh, mi, ss);
		printf("Std offset %d min, auto-DST %s, DST now %s (effective offset %d min)\n",
		       offset_min, dst_auto ? "ON" : "off", au_dst_active(gps.epoch) ? "yes" : "no",
		       effective_offset(gps.epoch));
	}

	printf("DIAGNOSIS: ");
	if (rx_chars == 0)
		printf("NO DATA on PD6. Not a firmware issue. Check GPS power + GND and that GPS TX goes to PD6 (not TX to TX).\n");
	else if (now - last_rx_ms > 3000)
		printf("DATA STOPPED: loose wire or GPS power dropout.\n");
	else if (passed == 0 && rx_bad * 10 > rx_chars)
		printf("GARBAGE on the line: wiring reaches the MCU but the baud rate is wrong. Use 'baud'.\n");
	else if (passed == 0)
		printf("Characters arrive but no valid NMEA. Try 'baud', 'raw', check wiring.\n");
	else if (failed * 4 > passed)
		printf("Many checksum errors: noisy/long wires or marginal baud rate.\n");
	else if (!gps_fix(now))
		printf("RX LINK OK, GPS is talking but has no fix yet: antenna / sky view (cold start can take minutes).\n");
	else
		printf("ALL OK. Communication and GPS fix are good.\n");

	if (dummy_active) {
		printf("\nDUMMY TEST ACTIVE: display uses simulated data (fix, %d sats). Type 'dummy' to stop.\n", dummy_sats_used());
		print_dummy_sats();
	}
}

static void print_help(void)
{
	printf("\nDebug commands (word + Enter):\n"
	       "  status (s)  report      raw (r)  raw NMEA echo on/off\n"
#if DEBUG_CONSOLE >= 2
	       "  baud (b)    cycle GPS baud 9600/38400/115200/4800\n"
	       "  txtest (t)  ask GPS to stop GSV (tests MCU TX -> GPS RX)   restore (y)  GSV on again\n"
#endif
	       "  dummy (d)   dummy test: simulated fix, speed, time\n"
	       "  dht         detect + read the temperature sensor now (DHT11/22 or DS18B20)\n"
	       "  exit        leave debug mode (stops raw echo and dummy)\n");
}

static void run_command(uint32_t now)
{
	const char *c = cmd_buf;
	if (!strcmp(c, "debug")) {
		if (!debug_mode) { debug_mode = 1; printf("\nDEBUG MODE ON\n"); print_help(); }
		print_status();
		return;
	}
	if (!debug_mode) return;                            /* silent outside debug mode */

	if      (!strcmp(c, "status")  || !strcmp(c, "s")) print_status();
	else if (!strcmp(c, "raw")     || !strcmp(c, "r")) { raw_echo = !raw_echo; printf("\nRaw NMEA echo %s\n", raw_echo ? "ON" : "OFF"); }
#if DEBUG_CONSOLE >= 2
	else if (!strcmp(c, "baud")    || !strcmp(c, "b")) {
		baud_idx = (baud_idx + 1) % NUM_BAUDS;
		gps_uart_set_baud(BAUDS[baud_idx]);
		rx_stats_reset(now);
		printf("\nGPS UART baud now %u, stats reset\n", (unsigned)BAUDS[baud_idx]);
	}
	else if (!strcmp(c, "txtest")  || !strcmp(c, "t")) {
		gps_send_cmd("PCAS03,1,1,1,0,1,1,0,1");
		printf("TX test sent. If the GSV age keeps growing in 'status', MCU TX -> GPS RX works.\n");
	}
	else if (!strcmp(c, "restore") || !strcmp(c, "y")) {
		gps_send_cmd("PCAS03,1,1,1,1,1,1,0,1");
		printf("GSV restore sent (a GPS power cycle also restores defaults).\n");
	}
#endif
	else if (!strcmp(c, "dummy")   || !strcmp(c, "d")) {
		set_dummy(!dummy_active);
		if (dummy_active) {
			printf("\nDUMMY TEST ON: simulated fix, %d satellites; speed (with GPS-like jitter, starting with a\n"
			       "standing period) sweeps 0-110 km/h and back every 40 s. The real GPS is ignored by the\n"
			       "display until you type 'dummy' again; a DUMMY label shows on the OLED.\n", dummy_sats_used());
			print_dummy_sats();
		} else printf("\nDUMMY TEST OFF: display uses the real GPS again.\n");
	}
	else if (!strcmp(c, "dht"))                       { temp_sensor_redetect(now, gps_poll); print_dht(); }
	else if (!strcmp(c, "help")    || !strcmp(c, "?")) print_help();
	else if (!strcmp(c, "exit")) { raw_echo = 0; set_dummy(0); debug_mode = 0; printf("\nDEBUG MODE OFF\n"); }
	else printf("Unknown command. Type 'help'.\n");
}

#endif /* DEBUG_CONSOLE */

/* ------------------------------------------------------------------ */
/*  Main                                                               */
/* ------------------------------------------------------------------ */
int main(void)
{
	SystemInit();
	funGpioInitAll();
	timebase_init();
	keys_init();

	cfg_load();
	filter_reset();
	gps_init();
	gps_uart_begin();
	oled_init();
	corrupt_window_reset(millis());

	Snap snap, prev;
	uint8_t have_prev = 0;
	uint32_t last_draw = 0, last_probe = 0, last_full = 0;
	uint8_t force_full = 1;

	while (1) {
		uint32_t now = millis();
		gps_poll();
		corrupt_update(now);
		poll_speed(now);
		poll_dht(now);

#if DEBUG_CONSOLE
		poll_input();                                   /* debug-wire input (minichlink -T) */
		if (cmd_ready) { run_command(now); cmd_len = 0; cmd_ready = 0; }
#endif

		for (int i = 0; i < NUM_KEYS; i++) key_update(&keys[i], now);
		Key *K1 = &keys[0], *K2 = &keys[1], *K3 = &keys[2], *K4 = &keys[3];

		if (K1->ev_press) {
			if (screen == SCR_ADJUST) cfg_save();
			screen = SCR_SPEED;
		}
		if (K4->ev_press && screen != SCR_ADJUST) screen = SCR_TEMP;
		if (K2->ev_long) {
			if (screen == SCR_ADJUST) { cfg_save(); screen = SCR_TIME; }
			else                      { screen = SCR_ADJUST; }
		}
		if (K2->ev_release && !K2->ev_release_was_long && (screen == SCR_SPEED || screen == SCR_TEMP)) screen = SCR_TIME;
		if (screen == SCR_ADJUST && K2->ev_release && !K2->ev_release_was_long) dst_auto ^= 1;   /* toggle auto-DST */

		if (screen == SCR_ADJUST) {
			if (K3->ev_press || K3->ev_repeat) { offset_min += 30; if (offset_min > 14 * 60) offset_min = 14 * 60; }
			if (K4->ev_press || K4->ev_repeat) { offset_min -= 30; if (offset_min < -12 * 60) offset_min = -12 * 60; }
		}

		if (!oled_ok && now - last_probe >= 1000) {     /* OLED missing or powered late: keep trying */
			last_probe = now;
			oled_init();
			have_prev = 0;
			force_full = 1;
		}

		if (oled_ok && now - last_draw >= DISPLAY_MS) {
			last_draw = now;
			build_snap(&snap, now);
			uint8_t full = force_full || (now - last_full) >= FULL_REFRESH_MS;
			if (full || !have_prev || memcmp(&snap, &prev, sizeof snap)) {   /* redraw only when something changed */
				display_refresh(&snap, full);               /* ... and then only the pages that differ */
				if (full) { last_full = now; force_full = 0; }
				prev = snap;
				have_prev = 1;
			}
		}
	}
}