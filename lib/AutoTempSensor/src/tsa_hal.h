/*
 * tsa_hal.h - hardware hooks used by AutoTempSensor.
 *
 * The library itself is plain C with no hardware access. The application (or the bundled
 * Arduino adapter, AutoTempSensor_arduino.cpp, used automatically when ARDUINO is defined)
 * provides these functions for the one data pin the sensor is on.
 *
 * Wiring: DHT11 / DHT22 / DS18B20 data pin to a GPIO. The DS18B20 needs VDD (no parasite power)
 * and a 4.7 k pull-up from DATA to VDD.
 */
#ifndef TSA_HAL_H
#define TSA_HAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void     tsa_hal_line_low(void);       /* drive the data line low (push-pull output)          */
void     tsa_hal_line_release(void);   /* release the data line (input with pull-up)           */
uint8_t  tsa_hal_line_read(void);      /* non-zero = line is high                              */
uint32_t tsa_hal_ticks(void);          /* free-running up-counter, wraps at 2^32                */
extern const uint8_t tsa_hal_ticks_per_us;   /* tsa_hal_ticks() counts per microsecond          */
void     tsa_hal_delay_us(uint32_t us);
void     tsa_hal_delay_ms(uint32_t ms);
uint32_t tsa_hal_millis(void);         /* milliseconds since start (used by the blocking redetect) */
void     tsa_hal_irq_off(void);        /* 1-Wire bit slots are timed with interrupts off (~70 us)  */
void     tsa_hal_irq_on(void);

#ifdef __cplusplus
}
#endif

/* Short names used inside the drivers */
#define DHT_LINE_LOW()     tsa_hal_line_low()
#define DHT_LINE_RELEASE() tsa_hal_line_release()
#define DHT_LINE_READ()    tsa_hal_line_read()
#define DHT_TICKS()        tsa_hal_ticks()
#define DHT_TICKS_PER_US   tsa_hal_ticks_per_us
#define DHT_DELAY_MS(n)    tsa_hal_delay_ms(n)
#define OW_DELAY_US(n)     tsa_hal_delay_us(n)
#define OW_IRQ_OFF()       tsa_hal_irq_off()
#define OW_IRQ_ON()        tsa_hal_irq_on()

#endif /* TSA_HAL_H */
