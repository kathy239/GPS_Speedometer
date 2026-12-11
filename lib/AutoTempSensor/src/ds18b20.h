/*
 * ds18b20.h - DS18B20 / DS1822 1-Wire temperature sensor, bit-banged on the same pin as the DHT.
 * Uses the hardware hooks in tsa_hal.h.
 *
 * Wiring: VDD -> 3.3 V (parasite power is NOT supported), GND, DQ -> the data pin with a 4.7 k
 * pull-up to 3.3 V. The chip's internal pull-up (~40 k) is too weak for 1-Wire timing.
 *
 * Only ONE device may be on the line (the driver uses Skip ROM). Detection reads the ROM code and
 * accepts it only if the CRC is right and the family code is 0x28 (DS18B20) or 0x22 (DS1822), so a
 * DHT on the same pin is never mistaken for a DS18B20.
 *
 * Reading is split in two steps so the main loop never blocks for the 750 ms conversion:
 *   ds_start()  starts a conversion        (~1.5 ms)
 *   ds_read()   reads the result 800 ms later (~6 ms)
 */
#ifndef DS18B20_H
#define DS18B20_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { DS_E_OK = 0, DS_E_NO_DEVICE, DS_E_CRC, DS_E_RANGE };

#define DS_CONVERT_MS 800            /* 12-bit conversion takes up to 750 ms */

/* The DS_E_* results expressed as DHT_E_* codes, so one error variable / one message table serves both. */
extern const uint8_t DS_TO_DHT_ERR[4];

extern uint8_t ds_rom[8];            /* ROM code of the detected sensor (family, 6 bytes serial, CRC) */
extern uint8_t ds_fresh;             /* 1 until the first real reading: the power-on value is 85.0 C */

uint8_t ds_probe(void);              /* 1 = a DS18B20 / DS1822 is on the line; fills ds_rom   */
uint8_t ds_start(void);              /* start a conversion; 0 = the sensor did not answer     */
uint8_t ds_read(int16_t *t10);       /* read the last conversion, 0.1 C; returns a DS_E_* code */

#ifdef __cplusplus
}
#endif

#endif /* DS18B20_H */
