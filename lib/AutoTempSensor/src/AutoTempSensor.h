/*
 * AutoTempSensor - DHT11 / DHT22 / DS18B20 on one pin, type detected automatically.
 *
 * C API (any platform): temp_sensor.h, with hardware hooks from tsa_hal.h that you implement.
 * Arduino: the hooks are provided for you; use the AutoTempSensor class below.
 *
 * Only one sensor per program (the library keeps its state in globals to stay small on
 * 16 KB microcontrollers).
 */
#ifndef AUTO_TEMP_SENSOR_H
#define AUTO_TEMP_SENSOR_H

#include "tsa_hal.h"
#include "dht.h"
#include "ds18b20.h"
#include "temp_sensor.h"

#if defined(__cplusplus) && defined(ARDUINO)
class AutoTempSensor {
public:
	/* Pin the sensor data line is on. The internal pull-up is enabled; a DS18B20 also needs 4.7 k. */
	void begin(uint8_t pin);

	/* Call from loop() as often as you like. Returns true when a new reading arrived. */
	bool update();

	bool        ok() const          { return dht_ok != 0; }            /* recent good reading */
	float       temperature() const { return dht_temp10 / 10.0f; }    /* deg C               */
	float       humidity() const    { return dht_hum10 / 10.0f; }     /* %RH, 0 for DS18B20  */
	int16_t     temperature10() const { return dht_temp10; }          /* 0.1 deg C           */
	int16_t     humidity10() const    { return dht_hum10; }           /* 0.1 %RH             */
	uint8_t     type() const        { return dht_ok ? temp_src_cur : (uint8_t)TSRC_NONE; }   /* TSRC_* */
	const char *typeName() const    { return temp_sensor_name(type()); }
	bool        hasHumidity() const { return type() == TSRC_DHT11 || type() == TSRC_DHT22; }
	uint8_t     lastError() const   { return dht_err_last; }          /* DHT_E_*, 255 = not read yet */
	const char *errorText() const   { return temp_sensor_err_text(); }

	/* Detect again and read now (blocks up to ~0.85 s). idle() is called every ms while waiting. */
	void redetect(void (*idle)(void) = nullptr);

private:
	uint32_t last_ok_ = 0;
};
#endif

#endif /* AUTO_TEMP_SENSOR_H */
