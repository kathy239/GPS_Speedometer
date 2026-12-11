/*
 * gps.h - NMEA GPS parser (RMC + GGA) with receive statistics and a corrupt-data detector.
 * Part of NmeaGps. Hardware-free: feed it the received bytes with gps_rx_char().
 * Integer only (no floats), small enough for a 16 KB CH32V003.
 */
#ifndef GPS_H
#define GPS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Settings: override with -D build flags if needed */
#ifndef GPS_STALE_MS
#define GPS_STALE_MS        3000   /* RMC older than this = no fix            */
#endif
#ifndef TIME_STALE_MS
#define TIME_STALE_MS       5000   /* date/time older than this = no time     */
#endif
#ifndef CORRUPT_WINDOW_MS
#define CORRUPT_WINDOW_MS   5000   /* corrupt-data detector window            */
#endif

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

/* Receive statistics */
extern uint32_t rx_chars, rx_bad, last_rx_ms;   /* bytes received, non-printable bytes, millis of last byte */
extern uint32_t passed_base, failed_base;    /* gps.passed / gps.failed at the last rx_stats_reset() */
extern uint8_t  data_corrupt;                /* result of the last corrupt-data window */

void gps_init(void);                         /* call once before use */
void gps_rx_char(uint8_t c, uint32_t now);   /* one received byte: statistics + parser */
void nmea_feed(char c, uint32_t now);        /* parser only, without statistics */
int  gps_fix(uint32_t now);                  /* 1 = recent RMC with status 'A' */
int  gps_time_ok(uint32_t now);              /* 1 = recent valid date/time      */

/* Corrupt-data detector: call corrupt_update() from the main loop. data_corrupt is set when, over
 * CORRUPT_WINDOW_MS, bytes arrived but no sentence passed, or many checksums failed, or many
 * bytes were non-printable (typically a wrong baud rate or a noisy line). */
void corrupt_window_reset(uint32_t now);
void corrupt_update(uint32_t now);
void rx_stats_reset(uint32_t now);           /* e.g. after changing the baud rate */

/* Build "$<body>*CS\r\n" in out (needs strlen(body) + 7 bytes). Returns the length. */
uint8_t nmea_make_sentence(char *out, const char *body);

#ifdef __cplusplus
}
#endif

#endif /* GPS_H */
