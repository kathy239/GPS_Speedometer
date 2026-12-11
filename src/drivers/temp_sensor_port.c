/* temp_sensor_port.c - AutoTempSensor hardware hooks for the CH32V003 (ch32v003fun), data pin PD4 */
#include "config/config.h"
#include "system/timebase.h"
#include "AutoTempSensor.h"

const uint8_t tsa_hal_ticks_per_us = DELAY_US_TIME;      /* SysTick ticks per microsecond (6 at HCLK/8) */

/* The pin changes are small functions, not inlined, to save flash. */
void __attribute__((noinline)) tsa_hal_line_low(void)     { funDigitalWrite(PIN_DHT, 0); funPinMode(PIN_DHT, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP); }
void __attribute__((noinline)) tsa_hal_line_release(void) { funDigitalWrite(PIN_DHT, 1); funPinMode(PIN_DHT, GPIO_CNF_IN_PUPD); }

uint8_t  tsa_hal_line_read(void)       { return funDigitalRead(PIN_DHT) ? 1 : 0; }
uint32_t tsa_hal_ticks(void)           { return SysTick->CNT; }
void     tsa_hal_delay_us(uint32_t us) { Delay_Us(us); }
void     tsa_hal_delay_ms(uint32_t ms) { Delay_Ms(ms); }
uint32_t tsa_hal_millis(void)          { return millis(); }
void     tsa_hal_irq_off(void)         { __disable_irq(); }
void     tsa_hal_irq_on(void)          { __enable_irq(); }
