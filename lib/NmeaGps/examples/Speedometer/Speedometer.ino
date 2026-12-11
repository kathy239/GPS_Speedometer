/*
 * Speedometer - print filtered speed and UTC time from an NMEA GPS (e.g. ATGM336H, NEO-6M).
 * Wiring: GPS TX to the board's RX1 (Serial1). For a board without Serial1, use SoftwareSerial.
 */
#include <NmeaGps.h>

NmeaGps gps_rx;

void setup()
{
	Serial.begin(115200);
	Serial1.begin(9600);                 /* most GPS modules default to 9600 baud */
	gps_rx.begin(Serial1);
}

void loop()
{
	gps_rx.update();

	static unsigned long last;
	if (millis() - last < 1000) return;
	last = millis();

	if (gps_rx.timeValid()) {
		uint8_t hh, mm, ss;
		NmeaGps::splitTime(gps_rx.epoch(), &hh, &mm, &ss);
		char t[12];
		snprintf(t, sizeof t, "%02u:%02u:%02u", (unsigned)hh, (unsigned)mm, (unsigned)ss);
		Serial.print(t);
		Serial.print(" UTC  ");
	}
	if (gps_rx.fix()) {
		Serial.print(gps_rx.speedKmh());
		Serial.print(" km/h  sats ");
		Serial.println(gps_rx.satellites());
	} else if (gps_rx.dataCorrupt()) {
		Serial.println("GPS data corrupt: check baud rate and wiring");
	} else {
		Serial.println("waiting for fix");
	}
}
