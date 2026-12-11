/*
 * pgo_hal.h - hardware hooks used by PagedOLED.
 *
 * The library is plain C with no hardware access. The application (or the bundled Arduino
 * adapter, PagedOLED_arduino.cpp, used automatically when ARDUINO is defined) provides these
 * functions for the two I2C pins. Both lines are driven push-pull, so the OLED board needs no
 * pull-up resistors; SDA is only released for the ACK bit.
 */
#ifndef PGO_HAL_H
#define PGO_HAL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void    pgo_hal_pins_init(void);       /* SDA and SCL as push-pull outputs                    */
void    pgo_hal_sda(uint8_t high);     /* set SDA level (while driven)                        */
void    pgo_hal_scl(uint8_t high);     /* set SCL level                                       */
void    pgo_hal_sda_release(void);     /* SDA as input with pull-up (the OLED answers ACK)    */
void    pgo_hal_sda_drive(void);       /* SDA back to push-pull output                        */
uint8_t pgo_hal_sda_read(void);        /* non-zero = SDA is high                              */
void    pgo_hal_delay_us(uint32_t us);
void    pgo_hal_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* PGO_HAL_H */
