/*
 * gps.c - GPS reading for the ATGM336H (NMEA 9600 baud on USART1)
 *   - USART1 RX interrupt into a ring buffer
 *   - NMEA parser (RMC + GGA), integer only
 *   - receive statistics, raw echo, corrupt-data detector
 */
#include <stdio.h>
#include <string.h>
#include "gps.h"
#include "calendar.h"
#include "timebase.h"

/* ------------------------------------------------------------------ */
/*  NMEA parser                                                        */
/* ------------------------------------------------------------------ */
GpsData gps;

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

void nmea_feed(char c, uint32_t now)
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

int gps_fix(uint32_t now)
{
	return gps.rmc_valid && gps.valid_ms && (now - gps.valid_ms) < GPS_STALE_MS;
}

int gps_time_ok(uint32_t now)
{
	return gps.have_time && (now - gps.time_ms) < TIME_STALE_MS;
}

/* ------------------------------------------------------------------ */
/*  GPS UART (USART1, RX interrupt into a ring buffer)                 */
/* ------------------------------------------------------------------ */
#define RX_RING 128
static volatile uint8_t rx_ring[RX_RING];
static volatile uint8_t rx_head, rx_tail;

void USART1_IRQHandler(void) INTERRUPT_DECORATOR;
void USART1_IRQHandler(void)
{
	if (USART1->STATR & (USART_STATR_RXNE | USART_STATR_ORE)) {
		uint8_t c = (uint8_t)USART1->DATAR;           /* reading clears RXNE / ORE */
		uint8_t n = (rx_head + 1) & (RX_RING - 1);
		if (n != rx_tail) { rx_ring[rx_head] = c; rx_head = n; }
	}
}

const uint32_t BAUDS[NUM_BAUDS] = { 9600, 38400, 115200, 4800 };
uint8_t baud_idx;

void gps_uart_set_baud(uint32_t baud)
{
	USART1->CTLR1 &= ~USART_CTLR1_UE;
	USART1->BRR = (FUNCONF_SYSTEM_CORE_CLOCK + baud / 2) / baud;
	USART1->CTLR1 |= USART_CTLR1_UE;
}

void gps_uart_begin(void)
{
	RCC->APB2PCENR |= RCC_APB2Periph_USART1;
	funPinMode(PIN_GPS_TX, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP_AF);
	funPinMode(PIN_GPS_RX, GPIO_CNF_IN_PUPD);
	funDigitalWrite(PIN_GPS_RX, 1);                    /* pull-up */
	USART1->CTLR1 = 0; USART1->CTLR2 = 0; USART1->CTLR3 = 0;
	USART1->BRR = (FUNCONF_SYSTEM_CORE_CLOCK + BAUDS[0] / 2) / BAUDS[0];
	USART1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE | USART_CTLR1_RXNEIE;
	NVIC_EnableIRQ(USART1_IRQn);
}

void gps_uart_puts(const char *s)
{
	while (*s) {
		while (!(USART1->STATR & USART_STATR_TXE));
		USART1->DATAR = (uint8_t)*s++;
	}
	while (!(USART1->STATR & USART_STATR_TC));
}

/* ------------------------------------------------------------------ */
/*  Receive statistics, raw echo, corrupt-data detector                */
/* ------------------------------------------------------------------ */
uint8_t  raw_echo;
uint32_t rx_chars, rx_bad, last_rx_ms;
uint32_t passed_base, failed_base;

uint8_t  data_corrupt;
static uint32_t win_start, win_passed0, win_failed0, win_chars0, win_bad0;

void corrupt_window_reset(uint32_t now)
{
	data_corrupt = 0;
	win_start = now;
	win_passed0 = gps.passed; win_failed0 = gps.failed;
	win_chars0 = rx_chars;    win_bad0 = rx_bad;
}

void corrupt_update(uint32_t now)
{
	if (now - win_start < CORRUPT_WINDOW_MS) return;
	uint32_t passed = gps.passed - win_passed0, failed = gps.failed - win_failed0;
	uint32_t chars = rx_chars - win_chars0,     bad = rx_bad - win_bad0;
	uint8_t corrupt = (chars != 0) && (passed == 0 || failed * 4 > passed || bad * 10 > chars);
	corrupt_window_reset(now);
	data_corrupt = corrupt;
}

void rx_stats_reset(uint32_t now)
{
	rx_chars = rx_bad = 0; last_rx_ms = 0;
	gps.last_gga = gps.last_rmc = gps.last_gsv = 0;
	passed_base = gps.passed; failed_base = gps.failed;
	corrupt_window_reset(now);
}

void gps_poll(void)
{
	uint32_t now = millis();
#if DEBUG_CONSOLE
	char chunk[24];
#endif
	uint8_t n = 0;
	while (rx_tail != rx_head) {
		uint8_t c = rx_ring[rx_tail];
		rx_tail = (rx_tail + 1) & (RX_RING - 1);
		rx_chars++; last_rx_ms = now;
		if (!((c >= 32 && c <= 126) || c == '\r' || c == '\n')) rx_bad++;
#if DEBUG_CONSOLE
		if (raw_echo && n < sizeof chunk) chunk[n++] = (char)c;
#endif
		nmea_feed((char)c, now);
	}
#if DEBUG_CONSOLE
	if (n) _write(0, chunk, n);                        /* raw NMEA echo via the debug wire */
#endif
	(void)n;
}

#if DEBUG_CONSOLE >= 2
/* Send a PCAS command to the GPS (debug console "txtest" / "restore"). */
void gps_send_cmd(const char *body)
{
	char out[40]; uint8_t cs = 0, n = 0;
	out[n++] = '$';
	for (const char *p = body; *p; p++) { cs ^= (uint8_t)*p; out[n++] = *p; }
	out[n++] = '*';
	out[n++] = "0123456789ABCDEF"[cs >> 4];
	out[n++] = "0123456789ABCDEF"[cs & 15];
	out[n++] = '\r'; out[n++] = '\n'; out[n] = 0;
	gps_uart_puts(out);
	printf("MCU TX -> GPS RX: %s", out);
}
#endif /* DEBUG_CONSOLE >= 2 */
