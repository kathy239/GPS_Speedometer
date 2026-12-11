/*
 * NmeaGps - small integer-only NMEA GPS parser for speedometers and clocks.
 *   gps.h           RMC + GGA parser (speed, UTC date/time, fix, satellites, HDOP),
 *                   receive statistics and a corrupt-data detector (wrong baud rate, noise)
 *   speed_filter.h  median -> smoothing -> standing detection -> stable km/h digit
 *   calendar.h      days since 1970 <-> date
 *
 * The C API is hardware-free: pass each received byte to gps_rx_char(c, millis).
 * Arduino: use the NmeaGps class below with any Stream (Serial1, SoftwareSerial, ...).
 * One receiver per program.
 */
#ifndef NMEA_GPS_H
#define NMEA_GPS_H

#include "gps.h"
#include "speed_filter.h"
#include "calendar.h"

#if defined(__cplusplus) && defined(ARDUINO)
class Stream;

class NmeaGps {
public:
	void begin(Stream &port);                   /* port already opened, e.g. Serial1.begin(9600) */

	/* Call from loop() as often as possible: reads the port, runs the parser and the speed
	 * filter. Returns true when a new speed reading was processed. */
	bool update();

	bool     fix() const;                       /* recent valid position fix */
	bool     timeValid() const;                 /* recent valid UTC date/time (works before a fix) */
	uint32_t epoch() const     { return gps.epoch; }        /* UTC seconds since 1970 */
	int16_t  speedKmh() const  { return filt.shown; }       /* filtered, stable integer km/h */
	float    rawSpeedKmh() const { return gps.speed_dkmh / 10.0f; }  /* last reading, unfiltered */
	uint8_t  satellites() const { return gps.sats; }
	float    hdop() const      { return gps.hdop10 < 0 ? -1.0f : gps.hdop10 / 10.0f; }
	bool     dataCorrupt() const { return data_corrupt != 0; }   /* check baud rate / wiring */

	/* UTC time of day / date from epoch(); add your offset in seconds for local time. */
	static void splitTime(uint32_t epoch, uint8_t *hh, uint8_t *mm, uint8_t *ss);
	static void splitDate(uint32_t epoch, int *year, int *month, int *day);

private:
	Stream *port_ = nullptr;
};
#endif

#endif /* NMEA_GPS_H */
