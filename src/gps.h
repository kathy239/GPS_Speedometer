/*
 * gps.h - GPS reading: USART1 receive (interrupt + ring buffer), NMEA parser (RMC + GGA),
 * receive statistics and the corrupt-data detector.
 * Integer only (no floats: the CH32V003 has no FPU).
 */
#ifndef GPS_H
#define GPS_H

#include <stdint.h>
#include "config.h"

#define GPS_STALE_MS        3000   /* RMC older than this = no fix            */
#define TIME_STALE_MS       5000   /* date/time older than this = no time     */
#define CORRUPT_WINDOW_MS   5000   /* corrupt-data detector window            */
#define NUM_BAUDS           4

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

extern GpsData gps;

/* UART baud rates the debug console can cycle through ("baud") */
extern const uint32_t BAUDS[NUM_BAUDS];
extern uint8_t  baud_idx;

/* Receive statistics */
extern uint8_t  raw_echo;                    /* 1 = echo raw NMEA to the debug console */
extern uint32_t rx_chars, rx_bad, last_rx_ms;
extern uint32_t passed_base, failed_base;
extern uint8_t  data_corrupt;                /* result of the last corrupt-data window */

/* NMEA parser */
void nmea_feed(char c, uint32_t now);        /* feed one received byte */
int  gps_fix(uint32_t now);                  /* 1 = recent RMC with status 'A' */
int  gps_time_ok(uint32_t now);              /* 1 = recent valid date/time      */

/* UART */
void gps_uart_begin(void);
void gps_uart_set_baud(uint32_t baud);
void gps_uart_puts(const char *s);
void gps_poll(void);                         /* drain the RX ring buffer into the parser */

/* Statistics / corrupt-data detector */
void corrupt_window_reset(uint32_t now);
void corrupt_update(uint32_t now);
void rx_stats_reset(uint32_t now);

#if DEBUG_CONSOLE >= 2
void gps_send_cmd(const char *body);         /* body without '$' and '*CS' */
#endif

#endif /* GPS_H */
