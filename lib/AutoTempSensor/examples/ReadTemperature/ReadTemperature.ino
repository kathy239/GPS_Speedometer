/*
 * ReadTemperature - print temperature (and humidity for a DHT) from a DHT11, DHT22 or DS18B20.
 * The sensor type is detected automatically, and you can swap sensors while it runs.
 *
 * Wiring: sensor data pin to SENSOR_PIN. A DS18B20 needs VDD (not parasite power) and a
 * 4.7 k pull-up from DATA to VDD; DHT modules usually have their pull-up on board.
 */
#include <AutoTempSensor.h>

#define SENSOR_PIN 4

AutoTempSensor sensor;

void setup()
{
	Serial.begin(115200);
	sensor.begin(SENSOR_PIN);
	Serial.println("AutoTempSensor: waiting for the first reading...");
}

void loop()
{
	if (sensor.update()) {
		Serial.print(sensor.typeName());
		Serial.print(": ");
		Serial.print(sensor.temperature(), 1);
		Serial.print(" C");
		if (sensor.hasHumidity()) {
			Serial.print(", ");
			Serial.print(sensor.humidity(), 1);
			Serial.print(" %RH");
		}
		Serial.println();
	}

	static uint32_t last_report;
	if (!sensor.ok() && millis() - last_report > 5000) {
		last_report = millis();
		Serial.print("No sensor reading: ");
		Serial.println(sensor.errorText());
	}
}
