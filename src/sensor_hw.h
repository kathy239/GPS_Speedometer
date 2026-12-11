/*
 * sensor_hw.h - pin hooks for the temperature sensor data pin (PD4), used by dht.c and ds18b20.c.
 * The pin changes are small functions (in dht.c), not macros, to save flash.
 */
#ifndef SENSOR_HW_H
#define SENSOR_HW_H

#include "config.h"

void dht_hw_low(void);             /* drive the data line low (push-pull)        */
void dht_hw_release(void);         /* release the data line (input with pull-up) */

#define DHT_LINE_LOW()     dht_hw_low()
#define DHT_LINE_RELEASE() dht_hw_release()
#define DHT_LINE_READ()    funDigitalRead(PIN_DHT)
#define DHT_TICKS()        (SysTick->CNT)
#define DHT_TICKS_PER_US   DELAY_US_TIME      /* 6 ticks per microsecond (SysTick = HCLK/8) */
#define DHT_DELAY_MS(n)    Delay_Ms(n)

/* 1-Wire (DS18B20) extras */
#define OW_DELAY_US(n)     Delay_Us(n)
#define OW_IRQ_OFF()       __disable_irq()     /* every bit slot is timed with interrupts off */
#define OW_IRQ_ON()        __enable_irq()

#endif /* SENSOR_HW_H */
