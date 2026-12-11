/* dht.h - DHT11 / DHT22 driver (bit-banged single-wire protocol). Hardware hooks: tsa_hal.h */
#ifndef DHT_H
#define DHT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DHT_TYPE_AUTO 0
#define DHT_TYPE_11   11
#define DHT_TYPE_22   22

enum {
	DHT_OK = 0,
	DHT_E_LINE_LOW,
	DHT_E_NO_RESPONSE,
	DHT_E_RESPONSE,
	DHT_E_BIT_TIMEOUT,
	DHT_E_CHECKSUM,
	DHT_E_RANGE
};

extern uint8_t dht_raw[5];         /* last received frame (for debugging) */
extern uint8_t dht_bits;           /* bits received in the last read      */

/* Read the sensor. Takes ~25 ms. type: DHT_TYPE_11, DHT_TYPE_22 or DHT_TYPE_AUTO.
 * Returns DHT_OK or an error code; t10/h10 (0.1 units) only set on success. */
uint8_t     dht_read(uint8_t type, int16_t *t10, int16_t *h10);
const char *dht_err_text(uint8_t e);

#ifdef __cplusplus
}
#endif

#endif /* DHT_H */
