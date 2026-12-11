/*
 * temp_sensor.h - DHT11 / DHT22 / DS18B20 on one pin, auto-detected (part of AutoTempSensor).
 * Detection: a 1-Wire reset + ROM read (CRC checked) finds a DS18B20. If nothing answers, the pin is
 * read as a DHT (DHT_TYPE_AUTO tells DHT11 from DHT22). After SENS_FAIL_REDETECT failed reads in a
 * row the type is forgotten and detected again, so the sensor can be swapped while running.
 */
#ifndef TEMP_SENSOR_H
#define TEMP_SENSOR_H

#include <stdint.h>
#include "dht.h"
#include "ds18b20.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Settings: override with -D build flags if needed */
#ifndef DHT_TYPE
#define DHT_TYPE           DHT_TYPE_AUTO  /* DHT_TYPE_AUTO, DHT_TYPE_11 or DHT_TYPE_22 */
#endif
#ifndef DHT_POLL_MS
#define DHT_POLL_MS        3000           /* DHT22 needs >= 2 s between reads        */
#endif
#ifndef DHT_STALE_MS
#define DHT_STALE_MS       10000          /* reading older than this = not ok        */
#endif
#ifndef SENS_FAIL_REDETECT
#define SENS_FAIL_REDETECT 5              /* failed reads in a row before detecting again */
#endif
#ifndef TSA_FIRST_POLL_MS
#define TSA_FIRST_POLL_MS  2500           /* first read this long after start        */
#endif

enum { TSRC_NONE, TSRC_DHT11, TSRC_DHT22, TSRC_DS18B20 };   /* temperature sensor type (shown on screen) */
enum { SENS_NONE, SENS_DHT, SENS_DS18B20 };                 /* detected sensor kind */

extern uint8_t  dht_ok;                   /* 1 = recent good reading, any sensor type */
extern int16_t  dht_temp10, dht_hum10;    /* hum10 is 0 and unused for the DS18B20    */
extern uint8_t  dht_err_last;             /* last result as a DHT_E_* code, 255 = not read yet */
extern uint32_t dht_last_ok;              /* millis of the last good reading, 0 = never */
extern uint8_t  sens_kind;                /* SENS_* */
extern uint8_t  temp_src_cur;             /* TSRC_* of the last good reading */

/* The variables above are results: read them, do not write them. */

/* Call often from the main loop with the current millis. Never blocks for a DS18B20 conversion;
 * a DHT read blocks ~25 ms every DHT_POLL_MS. */
void temp_sensor_update(uint32_t now);

/* Forget the sensor type, detect again and read now. Blocks ~0.85 s for a DS18B20; `idle`
 * (may be NULL) is called once per millisecond while waiting, e.g. to keep draining a UART. */
void temp_sensor_redetect(uint32_t now, void (*idle)(void));

const char *temp_sensor_name(uint8_t tsrc);   /* "TEMP" (none), "DHT11", "DHT22", "DS18B20" */
const char *temp_sensor_err_text(void);       /* text for dht_err_last, "not read yet" before the first read */

#ifdef __cplusplus
}
#endif

#endif /* TEMP_SENSOR_H */
