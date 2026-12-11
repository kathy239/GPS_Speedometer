/* AutoTempSensor_arduino.cpp - hardware hooks and class for Arduino. Compiled only under Arduino. */
#ifdef ARDUINO
#include <Arduino.h>
#include "AutoTempSensor.h"

static uint8_t tsa_pin = 0xFF;

extern "C" {
const uint8_t tsa_hal_ticks_per_us = 1;                 /* ticks = micros() */

void     tsa_hal_line_low(void)        { digitalWrite(tsa_pin, LOW); pinMode(tsa_pin, OUTPUT); }
void     tsa_hal_line_release(void)    { pinMode(tsa_pin, INPUT_PULLUP); }
uint8_t  tsa_hal_line_read(void)       { return digitalRead(tsa_pin) == HIGH; }
uint32_t tsa_hal_ticks(void)           { return (uint32_t)micros(); }
void     tsa_hal_delay_us(uint32_t us) { delayMicroseconds((unsigned int)us); }
void     tsa_hal_delay_ms(uint32_t ms) { delay(ms); }
uint32_t tsa_hal_millis(void)          { return (uint32_t)millis(); }
void     tsa_hal_irq_off(void)         { noInterrupts(); }
void     tsa_hal_irq_on(void)          { interrupts(); }
}

void AutoTempSensor::begin(uint8_t pin)
{
	tsa_pin = pin;
	tsa_hal_line_release();
}

bool AutoTempSensor::update()
{
	temp_sensor_update((uint32_t)millis());
	if (dht_ok && dht_last_ok != last_ok_) { last_ok_ = dht_last_ok; return true; }
	return false;
}

void AutoTempSensor::redetect(void (*idle)(void))
{
	temp_sensor_redetect((uint32_t)millis(), idle);
}
#endif /* ARDUINO */
