/* PagedOLED_arduino.cpp - hardware hooks and class for Arduino. Compiled only under Arduino. */
#ifdef ARDUINO
#include <Arduino.h>
#include "PagedOLED.h"

static uint8_t pgo_sda = 0xFF, pgo_scl = 0xFF;

extern "C" {
void    pgo_hal_pins_init(void)       { pinMode(pgo_sda, OUTPUT); pinMode(pgo_scl, OUTPUT); }
void    pgo_hal_sda(uint8_t high)     { digitalWrite(pgo_sda, high ? HIGH : LOW); }
void    pgo_hal_scl(uint8_t high)     { digitalWrite(pgo_scl, high ? HIGH : LOW); }
void    pgo_hal_sda_release(void)     { pinMode(pgo_sda, INPUT_PULLUP); }
void    pgo_hal_sda_drive(void)       { digitalWrite(pgo_sda, HIGH); pinMode(pgo_sda, OUTPUT); }
uint8_t pgo_hal_sda_read(void)        { return digitalRead(pgo_sda) == HIGH; }
void    pgo_hal_delay_us(uint32_t us) { delayMicroseconds((unsigned int)us); }
void    pgo_hal_delay_ms(uint32_t ms) { delay(ms); }
}

bool PagedOLED::begin(uint8_t sda_pin, uint8_t scl_pin)
{
	pgo_sda = sda_pin;
	pgo_scl = scl_pin;
	oled_init();
	return found();
}

static void (*pgo_user_draw)(void);
static void pgo_trampoline(const void *) { pgo_user_draw(); }

void PagedOLED::refresh(void (*draw)(void), bool force)
{
	pgo_user_draw = draw;
	gfx_refresh(pgo_trampoline, nullptr, force ? 1 : 0, nullptr);
}
#endif /* ARDUINO */
