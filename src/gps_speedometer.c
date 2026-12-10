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
 * Debug (silent by default). The CH32V003 has no USB, so the console runs over the
 * programming wire: connect a WCH-LinkE and run   minichlink -T
 * then type  debug  + Enter.   Commands: status raw baud txtest restore dummy help exit
 */

#include "ch32fun.h"
#include <stdio.h>
#include <string.h>
#include "gps_core.h"

/* Debug console size (flash is tight on the CH32V003, the console strings + printf are the biggest part):
 *   0 = no console at all (smallest)
 *   1 = lite: status, raw, dht, dummy, help, exit
 *   2 = full: lite + baud, txtest, restore and the dummy satellite table */
#ifndef DEBUG_CONSOLE
#define DEBUG_CONSOLE 1
#endif

/* ------------------------------------------------------------------ */
/*  Pins and settings                                                  */
/* ------------------------------------------------------------------ */
#define PIN_SDA   PC1
#define PIN_SCL   PC2
#define PIN_GPS_TX PD5            /* MCU TX -> GPS RX (USART1 default pins) */
#define PIN_GPS_RX PD6            /* MCU RX <- GPS TX                       */
#define PIN_DHT    PD4            /* DHT11 / DHT22 data pin                 */
#define DHT_TYPE   DHT_TYPE_AUTO  /* DHT_TYPE_AUTO, DHT_TYPE_11 or DHT_TYPE_22 */
#define DHT_POLL_MS  3000         /* DHT22 needs >= 2 s between reads        */
#define DHT_STALE_MS 10000
#define NUM_KEYS   4
static const uint8_t KEY_PINS[NUM_KEYS] = { PC3, PC4, PC5, PC6 };

/* DHT driver hooks (see dht.h). The pin changes are small functions, not macros, to save flash. */
static void __attribute__((noinline)) dht_hw_low(void)     { funDigitalWrite(PIN_DHT, 0); funPinMode(PIN_DHT, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP); }
static void __attribute__((noinline)) dht_hw_release(void) { funDigitalWrite(PIN_DHT, 1); funPinMode(PIN_DHT, GPIO_CNF_IN_PUPD); }
#define DHT_LINE_LOW()     dht_hw_low()
#define DHT_LINE_RELEASE() dht_hw_release()
#define DHT_LINE_READ()    funDigitalRead(PIN_DHT)
#define DHT_TICKS()        (SysTick->CNT)
#define DHT_TICKS_PER_US   DELAY_US_TIME      /* 6 ticks per microsecond (SysTick = HCLK/8) */
#define DHT_DELAY_MS(n)    Delay_Ms(n)
#include "dht.h"

/* DS18B20 (1-Wire) shares the pin and the three pin hooks above. */
#define OW_DELAY_US(n)     Delay_Us(n)
#define OW_IRQ_OFF()       __disable_irq()
#define OW_IRQ_ON()        __enable_irq()
#include "ds18b20.h"

#define LONG_PRESS_MS     800
#define DEBOUNCE_MS       25
#define REPEAT_DELAY_MS   500
#define REPEAT_RATE_MS    120
#define DISPLAY_MS        100
#define FULL_REFRESH_MS   10000     /* safety net: resend the whole screen this often */
#define DEFAULT_OFFSET    570       /* UTC+9:30 (Adelaide STANDARD time) */
#define OLED_ADDR_A       0x78      /* 0x3C << 1 (tried first)  */
#define OLED_ADDR_B       0x7A      /* 0x3D << 1 (tried second) */
#define OLED_COL_OFFSET   0         /* set to 2 for an SH1106 (1.3") controller */
#define CFG_ADDR          0x08003FC0u /* last 64-byte flash page holds the UTC offset + DST flag */
#define CFG_MAGIC         0xA55Bu   /* new magic: old saved offsets were DST-inclusive, so ignore them */

/* ------------------------------------------------------------------ */
/*  Time base (wrap-safe millis from SysTick)                          */
/* ------------------------------------------------------------------ */
static uint32_t ms_now, tick_last, tick_acc;

static uint32_t millis(void)
{
	uint32_t c = SysTick->CNT;
	tick_acc += c - tick_last;
	tick_last = c;
	while (tick_acc >= DELAY_MS_TIME) { tick_acc -= DELAY_MS_TIME; ms_now++; }
	return ms_now;
}

/* ------------------------------------------------------------------ */
/*  Keys                                                               */
/* ------------------------------------------------------------------ */
typedef struct {
	uint8_t  pin, down, raw, long_fired;
	uint32_t raw_changed, down_at, last_repeat;
	uint8_t  ev_press, ev_release, ev_long, ev_repeat, ev_release_was_long;
} Key;
static Key keys[NUM_KEYS];

static void key_update(Key *k, uint32_t now)
{
	k->ev_press = k->ev_release = k->ev_long = k->ev_repeat = k->ev_release_was_long = 0;
	uint8_t r = !funDigitalRead(k->pin);
	if (r != k->raw) { k->raw = r; k->raw_changed = now; }
	if ((now - k->raw_changed) >= DEBOUNCE_MS && k->raw != k->down) {
		k->down = k->raw;
		if (k->down) { k->ev_press = 1; k->down_at = now; k->last_repeat = now; k->long_fired = 0; }
		else         { k->ev_release = 1; k->ev_release_was_long = k->long_fired; }
	}
	if (k->down) {
		if (!k->long_fired && (now - k->down_at) >= LONG_PRESS_MS) { k->long_fired = 1; k->ev_long = 1; }
		if ((now - k->down_at) >= REPEAT_DELAY_MS && (now - k->last_repeat) >= REPEAT_RATE_MS) {
			k->last_repeat = now; k->ev_repeat = 1;
		}
	}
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

static const uint32_t BAUDS[] = { 9600, 38400, 115200, 4800 };
#define NUM_BAUDS 4
static uint8_t baud_idx;

static void gps_uart_set_baud(uint32_t baud)
{
	USART1->CTLR1 &= ~USART_CTLR1_UE;
	USART1->BRR = (FUNCONF_SYSTEM_CORE_CLOCK + baud / 2) / baud;
	USART1->CTLR1 |= USART_CTLR1_UE;
}

static void gps_uart_begin(void)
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

static void gps_uart_puts(const char *s)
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
static uint8_t  debug_mode, raw_echo;
static uint32_t rx_chars, rx_bad, last_rx_ms;
static uint32_t passed_base, failed_base;

#define CORRUPT_WINDOW_MS 5000
static uint8_t  data_corrupt;
static uint32_t win_start, win_passed0, win_failed0, win_chars0, win_bad0;

static void corrupt_window_reset(uint32_t now)
{
	data_corrupt = 0;
	win_start = now;
	win_passed0 = gps.passed; win_failed0 = gps.failed;
	win_chars0 = rx_chars;    win_bad0 = rx_bad;
}

static void corrupt_update(uint32_t now)
{
	if (now - win_start < CORRUPT_WINDOW_MS) return;
	uint32_t passed = gps.passed - win_passed0, failed = gps.failed - win_failed0;
	uint32_t chars = rx_chars - win_chars0,     bad = rx_bad - win_bad0;
	uint8_t corrupt = (chars != 0) && (passed == 0 || failed * 4 > passed || bad * 10 > chars);
	corrupt_window_reset(now);
	data_corrupt = corrupt;
}

static void rx_stats_reset(uint32_t now)
{
	rx_chars = rx_bad = 0; last_rx_ms = 0;
	gps.last_gga = gps.last_rmc = gps.last_gsv = 0;
	passed_base = gps.passed; failed_base = gps.failed;
	corrupt_window_reset(now);
}

static void gps_poll(void)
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

/* ------------------------------------------------------------------ */
/*  OLED (SSD1306, bit-banged I2C, page mode)                          */
/* ------------------------------------------------------------------ */
#define SDA_HI() funDigitalWrite(PIN_SDA, 1)
#define SDA_LO() funDigitalWrite(PIN_SDA, 0)
#define SCL_HI() funDigitalWrite(PIN_SCL, 1)
#define SCL_LO() funDigitalWrite(PIN_SCL, 0)
#define I2C_DLY() Delay_Us(1)

/* Both lines are driven push-pull, so the bus works even if the OLED board has no pull-up
 * resistors. SDA is only released (input) for the ACK clock so the OLED can answer. */
static uint8_t oled_addr = OLED_ADDR_A;
static uint8_t oled_ok;                 /* 1 = the OLED answered (ACK) at oled_addr   */
static uint32_t i2c_nacks;              /* bytes that were not acknowledged           */

static void i2c_pins_idle(void)
{
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	funPinMode(PIN_SCL, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	SDA_HI(); SCL_HI();
}

static void i2c_start(void) { SDA_HI(); SCL_HI(); I2C_DLY(); SDA_LO(); I2C_DLY(); SCL_LO(); }
static void i2c_stop(void)  { SDA_LO(); I2C_DLY(); SCL_HI(); I2C_DLY(); SDA_HI(); I2C_DLY(); }

static uint8_t i2c_write(uint8_t b)     /* returns 1 if the byte was acknowledged */
{
	for (uint8_t i = 0; i < 8; i++) {
		if (b & 0x80) SDA_HI(); else SDA_LO();
		b <<= 1;
		I2C_DLY(); SCL_HI(); I2C_DLY(); SCL_LO();
	}
	funPinMode(PIN_SDA, GPIO_CNF_IN_PUPD);             /* release SDA for the ACK bit */
	funDigitalWrite(PIN_SDA, 1);
	I2C_DLY(); SCL_HI(); I2C_DLY();
	uint8_t ack = !funDigitalRead(PIN_SDA);
	SCL_LO();
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	if (!ack) i2c_nacks++;
	return ack;
}

static uint8_t i2c_probe(uint8_t addr)
{
	i2c_start();
	uint8_t ack = i2c_write(addr);
	i2c_stop();
	return ack;
}

static void oled_cmd(uint8_t c)
{
	i2c_start(); i2c_write(oled_addr); i2c_write(0x00); i2c_write(c); i2c_stop();
}

static void oled_init(void)
{
	static const uint8_t seq[] = {
		0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x02,
		0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
	};
	i2c_pins_idle();
	Delay_Ms(100);                                      /* let the OLED power up */

	oled_ok = 0;
	if      (i2c_probe(OLED_ADDR_A)) { oled_addr = OLED_ADDR_A; oled_ok = 1; }
	else if (i2c_probe(OLED_ADDR_B)) { oled_addr = OLED_ADDR_B; oled_ok = 1; }
	if (!oled_ok) return;                               /* main loop retries every second */

	for (uint8_t i = 0; i < sizeof seq; i++) oled_cmd(seq[i]);

	oled_cmd(0xA5);                                     /* power-on test: every pixel lit ... */
	Delay_Ms(400);
	oled_cmd(0xA4);                                     /* ... then back to normal            */
}

/* Page write in ONE I2C transaction: command bytes use control byte 0x80, the data stream 0x40. */
static uint8_t oled_send_page(uint8_t page)             /* returns 1 if the OLED acknowledged */
{
	i2c_start();
	uint8_t ok = i2c_write(oled_addr);
	i2c_write(0x80); i2c_write(0xB0 | page);
	i2c_write(0x80); i2c_write(OLED_COL_OFFSET & 0x0F);
	i2c_write(0x80); i2c_write(0x10 | (OLED_COL_OFFSET >> 4));
	i2c_write(0x40);
	for (uint8_t i = 0; i < 128; i++) i2c_write(pg_buf[i]);
	i2c_stop();
	return ok;
}

/* Only pages whose pixels changed are sent (a hash of each rendered page is remembered), so a
 * redraw never rewrites the parts of the screen that stay the same. That removes the flicker.
 * `force` resends everything (after power-up, or periodically as a safety net in case the OLED
 * ever glitches and loses its contents). */
static uint32_t page_hash[8];
static uint8_t  page_valid;                             /* bit n set = page_hash[n] is what the OLED shows */

static uint32_t hash_page(void)                         /* FNV-1a */
{
	uint32_t h = 2166136261u;
	for (uint8_t i = 0; i < 128; i++) h = (h ^ pg_buf[i]) * 16777619u;
	return h;
}

static void oled_refresh(const Snap *s, uint8_t force)
{
	if (force) page_valid = 0;
	for (uint8_t pg = 0; pg < 8; pg++) {
		memset(pg_buf, 0, sizeof pg_buf);
		pg_y0 = pg * 8;
		draw_snap(s);
		uint32_t h = hash_page();
		if (!(page_valid & (1u << pg)) || h != page_hash[pg]) {
			if (oled_send_page(pg)) { page_hash[pg] = h; page_valid |= (uint8_t)(1u << pg); }
		}
		gps_poll();                                     /* keep draining GPS bytes */
	}
}

/* ------------------------------------------------------------------ */
/*  UTC offset + auto-DST flag in flash (one 64-byte page)             */
/* ------------------------------------------------------------------ */
static int     offset_min = DEFAULT_OFFSET;   /* STANDARD-time offset, minutes */
static uint8_t dst_auto   = 1;                /* 1 = apply Australian DST automatically */

/* Day number (days since 1970-01-01) of the first Sunday of a month. 1970-01-01 was a Thursday. */
static int32_t first_sunday(int y, int m)
{
	int32_t d = days_from_civil(y, m, 1);
	int wd = (int)((d + 4) % 7);                 /* 0 = Sunday */
	if (wd < 0) wd += 7;
	return d + (7 - wd) % 7;
}

/* DST (SA, NSW, VIC, TAS, ACT): first Sunday of October 02:00 standard time
 * until first Sunday of April 02:00 standard time. */
static uint8_t au_dst_active(uint32_t utc_epoch)
{
	uint32_t t = utc_epoch + (uint32_t)(int32_t)(offset_min * 60);   /* local standard time */
	int y, m, d;
	civil_from_days((int32_t)(t / 86400u), &y, &m, &d);
	uint32_t end   = (uint32_t)first_sunday(y, 4)  * 86400u + 7200u;
	uint32_t start = (uint32_t)first_sunday(y, 10) * 86400u + 7200u;
	return !(t >= end && t < start);             /* DST outside the April..October winter window */
}

static int effective_offset(uint32_t utc_epoch)
{
	return offset_min + ((dst_auto && au_dst_active(utc_epoch)) ? 60 : 0);
}

static void cfg_load(void)
{
	uint32_t w = *(volatile uint32_t *)CFG_ADDR;
	if ((w >> 16) == CFG_MAGIC) {
		offset_min = (int)(int8_t)(w & 0xFF) * 30;
		dst_auto   = (w >> 8) & 1;
	}
}

static void cfg_save(void)
{
	uint32_t word = ((uint32_t)CFG_MAGIC << 16) | ((uint32_t)(dst_auto & 1) << 8)
	              | (uint8_t)(int8_t)(offset_min / 30);
	volatile uint32_t *ptr = (volatile uint32_t *)CFG_ADDR;
	if (*ptr == word) return;                          /* nothing changed: spare the flash */

	__disable_irq();
	FLASH->KEYR = FLASH_KEY1;  FLASH->KEYR = FLASH_KEY2;
	FLASH->MODEKEYR = FLASH_KEY1;  FLASH->MODEKEYR = FLASH_KEY2;

	FLASH->CTLR = CR_PAGE_ER;                          /* erase the page */
	FLASH->ADDR = (uint32_t)CFG_ADDR;
	FLASH->CTLR = CR_STRT_Set | CR_PAGE_ER;
	while (FLASH->STATR & FLASH_STATR_BSY);

	FLASH->CTLR = CR_PAGE_PG;                          /* program the page */
	FLASH->CTLR = CR_BUF_RST | CR_PAGE_PG;
	FLASH->ADDR = (uint32_t)CFG_ADDR;
	while (FLASH->STATR & FLASH_STATR_BSY);
	for (int i = 0; i < 16; i++) {
		ptr[i] = (i == 0) ? word : 0xFFFFFFFFu;
		FLASH->CTLR = CR_PAGE_PG | FLASH_CTLR_BUF_LOAD;
		while (FLASH->STATR & FLASH_STATR_BSY);
	}
	FLASH->CTLR = CR_PAGE_PG | CR_STRT_Set;
	while (FLASH->STATR & FLASH_STATR_BSY);
	FLASH->CTLR = CR_LOCK_Set;
	__enable_irq();
}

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

/* ------------------------------------------------------------------ */
/*  Temperature sensor on PD4: DHT11 / DHT22 / DS18B20, auto-detected  */
/* ------------------------------------------------------------------ */
/* Detection: a 1-Wire reset + ROM read (CRC checked) finds a DS18B20. If nothing answers, the pin is
 * read as a DHT (DHT_TYPE_AUTO tells DHT11 from DHT22). After SENS_FAIL_REDETECT failed reads in a
 * row the type is forgotten and detected again, so the sensor can be swapped while running. */
enum { SENS_NONE, SENS_DHT, SENS_DS18B20 };
#define SENS_FAIL_REDETECT 5

static uint8_t  dht_ok;                                 /* 1 = recent good reading, any sensor type */
static int16_t  dht_temp10, dht_hum10;                  /* hum10 is 0 and unused for the DS18B20    */
static uint8_t  dht_err_last = 255;                     /* last result as a DHT_E_* code, 255 = not read yet */
static uint32_t dht_last_ok, dht_next_poll = 2500;      /* first read 2.5 s after power-up */
static uint8_t  sens_kind, sens_fail, temp_src_cur;     /* temp_src_cur: TSRC_* of the last good reading */
static uint8_t  ds_busy;                                /* 1 = DS18B20 conversion running */
static uint32_t ds_ready_ms;

static void sensor_good(uint32_t now, uint8_t src)
{
	sens_fail = 0; dht_ok = 1; dht_last_ok = now ? now : 1; temp_src_cur = src;
}

static void sensor_failed(void)
{
	if (++sens_fail >= SENS_FAIL_REDETECT) { sens_fail = 0; sens_kind = SENS_NONE; ds_busy = 0; }
}

static void dht_do_read(uint32_t now)                   /* blocks ~25 ms; the GPS interrupt keeps running */
{
	int16_t t, h;
	uint8_t e = dht_read(DHT_TYPE, &t, &h);
	dht_err_last = e;
	if (e == DHT_OK) {
		dht_temp10 = t; dht_hum10 = h;
		sens_kind = SENS_DHT;
		uint8_t is11 = (DHT_TYPE == DHT_TYPE_AUTO) ? (dht_raw[0] >= 4) : (DHT_TYPE == DHT_TYPE_11);
		sensor_good(now, is11 ? TSRC_DHT11 : TSRC_DHT22);
	} else if (sens_kind == SENS_DHT) {
		sensor_failed();
	}
}

static void ds_finish(uint32_t now)                     /* ~6 ms, called when the conversion is done */
{
	int16_t t = 0;
	uint8_t e = ds_read(&t);
	dht_err_last = DS_TO_DHT_ERR[e];
	if (e == DS_E_OK) { dht_temp10 = t; dht_hum10 = 0; sensor_good(now, TSRC_DS18B20); }
	else              sensor_failed();
}

static void sensor_poll(uint32_t now)
{
	if (sens_kind == SENS_DS18B20 || (sens_kind == SENS_NONE && ds_probe())) {
		if (sens_kind != SENS_DS18B20) { sens_kind = SENS_DS18B20; ds_fresh = 1; }
		if (ds_start()) { ds_busy = 1; ds_ready_ms = now + DS_CONVERT_MS; }
		else            { dht_err_last = DHT_E_NO_RESPONSE; sensor_failed(); }
		return;
	}
	dht_do_read(now);                                   /* a DHT, or nothing connected */
}

static void poll_dht(uint32_t now)
{
	if (dummy_active) return;
	if (ds_busy) {
		if ((int32_t)(now - ds_ready_ms) >= 0) { ds_busy = 0; ds_finish(now); }
	} else if ((int32_t)(now - dht_next_poll) >= 0) {
		dht_next_poll = now + DHT_POLL_MS;
		sensor_poll(now);
	}
	if (dht_ok && (now - dht_last_ok) >= DHT_STALE_MS) dht_ok = 0;
}

/* Debug command "dht": forget the type, detect again and read now (blocks ~0.85 s for a DS18B20). */
static void sensor_debug(uint32_t now)
{
	ds_busy = 0; sens_fail = 0; sens_kind = SENS_NONE;
	if (ds_probe()) {
		sens_kind = SENS_DS18B20; ds_fresh = 1;
		if (ds_start()) {
			for (int i = 0; i < DS_CONVERT_MS; i++) { Delay_Ms(1); gps_poll(); }
			ds_finish(millis());
		} else dht_err_last = DHT_E_NO_RESPONSE;
	} else {
		dht_do_read(now);
	}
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
	if (!gps_fix(now)) { filter_reset(); gps.speed_new = 0; return; }   /* no fix: forget old readings */
	if (gps.speed_new) { gps.speed_new = 0; filter_add(gps.speed_dkmh); }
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
		uint32_t sod = e % 86400u;
		int y, m, d;
		civil_from_days((int32_t)(e / 86400u), &y, &m, &d);
		s->have_time = 1;
		s->hh = (uint8_t)(sod / 3600u); s->mm = (uint8_t)(sod / 60u % 60u); s->ss = (uint8_t)(sod % 60u);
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
	       dht_err_last == 255 ? "not read yet" : dht_err_text(dht_err_last));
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
		civil_from_days((int32_t)(gps.epoch / 86400u), &y, &m, &d);
		uint32_t sod = gps.epoch % 86400u;
		printf("UTC: %d-%d-%d %d:%d:%d\n", y, m, d, (int)(sod / 3600), (int)(sod / 60 % 60), (int)(sod % 60));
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

#if DEBUG_CONSOLE >= 2
static void gps_send_cmd(const char *body)              /* body without '$' and '*CS' */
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
	else if (!strcmp(c, "dht"))                       { sensor_debug(now); print_dht(); }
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
	tick_last = SysTick->CNT;

	for (int i = 0; i < NUM_KEYS; i++) {
		keys[i].pin = KEY_PINS[i];
		funPinMode(KEY_PINS[i], GPIO_CNF_IN_PUPD);
		funDigitalWrite(KEY_PINS[i], 1);                /* pull-up */
	}

	cfg_load();
	filter_reset();
	gps.hdop10 = -1;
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
				oled_refresh(&snap, full);                  /* ... and then only the pages that differ */
				if (full) { last_full = now; force_full = 0; }
				prev = snap;
				have_prev = 1;
			}
		}
	}
}