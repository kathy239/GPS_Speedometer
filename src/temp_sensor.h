/*
 * temp_sensor.h - temperature sensor on PD4: DHT11 / DHT22 / DS18B20, auto-detected.
 * Detection: a 1-Wire reset + ROM read (CRC checked) finds a DS18B20. If nothing answers, the pin is
 * read as a DHT (DHT_TYPE_AUTO tells DHT11 from DHT22). After SENS_FAIL_REDETECT failed reads in a
 * row the type is forgotten and detected again, so the sensor can be swapped while running.
 */
#ifndef TEMP_SENSOR_H
#define TEMP_SENSOR_H

#include <stdint.h>
#include "dht.h"

#define DHT_TYPE           DHT_TYPE_AUTO  /* DHT_TYPE_AUTO, DHT_TYPE_11 or DHT_TYPE_22 */
#define DHT_POLL_MS        3000           /* DHT22 needs >= 2 s between reads        */
#define DHT_STALE_MS       10000
#define SENS_FAIL_REDETECT 5

enum { TSRC_NONE, TSRC_DHT11, TSRC_DHT22, TSRC_DS18B20 };   /* temperature sensor type (shown on screen) */
enum { SENS_NONE, SENS_DHT, SENS_DS18B20 };                 /* detected sensor kind */

extern uint8_t  dht_ok;                   /* 1 = recent good reading, any sensor type */
extern int16_t  dht_temp10, dht_hum10;    /* hum10 is 0 and unused for the DS18B20    */
extern uint8_t  dht_err_last;             /* last result as a DHT_E_* code, 255 = not read yet */
extern uint32_t dht_last_ok;              /* millis of the last good reading, 0 = never */
extern uint8_t  sens_kind;                /* SENS_* */
extern uint8_t  temp_src_cur;             /* TSRC_* of the last good reading */

void temp_sensor_update(uint32_t now);    /* call from the main loop; never blocks for a DS18B20 conversion */
void sensor_debug(uint32_t now);          /* forget the type, detect again and read now (blocks ~0.85 s) */

#endif /* TEMP_SENSOR_H */
