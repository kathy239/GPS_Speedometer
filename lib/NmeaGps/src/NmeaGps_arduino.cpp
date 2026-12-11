/* NmeaGps_arduino.cpp - Arduino class for NmeaGps. Compiled only under Arduino. */
#ifdef ARDUINO
#include <Arduino.h>
#include "NmeaGps.h"

void NmeaGps::begin(Stream &port)
{
	port_ = &port;
	gps_init();
	filter_reset();
	corrupt_window_reset(millis());
}

bool NmeaGps::update()
{
	uint32_t now = millis();
	while (port_ && port_->available() > 0) gps_rx_char((uint8_t)port_->read(), now);
	corrupt_update(now);

	return gps_speed_update(now) != 0;
}

bool NmeaGps::fix() const       { return gps_fix(millis()) != 0; }
bool NmeaGps::timeValid() const { return gps_time_ok(millis()) != 0; }

void NmeaGps::splitTime(uint32_t e, uint8_t *hh, uint8_t *mm, uint8_t *ss)
{
	time_of_day(e, hh, mm, ss);
}

void NmeaGps::splitDate(uint32_t e, int *year, int *month, int *day)
{
	civil_from_days((int32_t)(e / 86400u), year, month, day);
}
#endif /* ARDUINO */
