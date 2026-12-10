
#ifndef DHT_H
#define DHT_H

#include <stdint.h>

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

static uint8_t dht_raw[5];      
static uint8_t dht_bits;         

/* Wait until the line is at `level`. Returns elapsed ticks, or -1 on timeout. */
#define DHT_US(n) ((uint32_t)(n) * DHT_TICKS_PER_US)

static int32_t __attribute__((noinline)) dht_wait(uint8_t level, uint32_t timeout_ticks)
{
	uint32_t t0 = DHT_TICKS();
	while ((DHT_LINE_READ() ? 1 : 0) != level) {
		if ((uint32_t)(DHT_TICKS() - t0) > timeout_ticks) return -1;
	}
	return (int32_t)(DHT_TICKS() - t0);
}

/* Decode a checked frame. type: DHT_TYPE_11, DHT_TYPE_22 or DHT_TYPE_AUTO. t10/h10 in 0.1 units. */
static uint8_t dht_decode(const uint8_t b[5], uint8_t type, int16_t *t10, int16_t *h10)
{
	if (type == DHT_TYPE_AUTO) type = (b[0] >= 4) ? DHT_TYPE_11 : DHT_TYPE_22;   /* DHT22 humidity high byte is 0..3 */
	int16_t h, t;
	if (type == DHT_TYPE_11) {
		h = (int16_t)(b[0] * 10 + (b[1] < 10 ? b[1] : 0));
		t = (int16_t)(b[2] * 10 + ((b[3] & 0x7F) < 10 ? (b[3] & 0x7F) : 0));
		if (b[3] & 0x80) t = -t;
	} else {
		h = (int16_t)(((uint16_t)b[0] << 8) | b[1]);
		t = (int16_t)((((uint16_t)b[2] & 0x7F) << 8) | b[3]);
		if (b[2] & 0x80) t = -t;
	}
	if (h < 0 || h > 1000 || t < -400 || t > 800) return DHT_E_RANGE;
	*t10 = t; *h10 = h;
	return DHT_OK;
}

/* Read the sensor. Takes ~25 ms. Returns DHT_OK or an error code; t10/h10 only set on success. */
static uint8_t dht_read(uint8_t type, int16_t *t10, int16_t *h10)
{
	int32_t t;
	for (int i = 0; i < 5; i++) dht_raw[i] = 0;
	dht_bits = 0;

	DHT_LINE_RELEASE();
	DHT_DELAY_MS(2);                         /* make sure the line idles high first */
	DHT_LINE_LOW();
	DHT_DELAY_MS(20);                        /* start pulse */
	DHT_LINE_RELEASE();

	if (dht_wait(1, DHT_US(200)) < 0) return DHT_E_LINE_LOW;       /* line rises through the pull-up   */
	if (dht_wait(0, DHT_US(120)) < 0) return DHT_E_NO_RESPONSE;    /* sensor pulls low after 20-40 us  */
	if (dht_wait(1, DHT_US(150)) < 0) return DHT_E_RESPONSE;       /* ... for ~80 us                   */
	if (dht_wait(0, DHT_US(150)) < 0) return DHT_E_RESPONSE;       /* ... high for ~80 us              */

	const uint32_t thresh = DHT_US(40);         /* high pulse: ~27 us = 0, ~70 us = 1 */
	for (int i = 0; i < 40; i++) {
		if (dht_wait(1, DHT_US(120)) < 0) return DHT_E_BIT_TIMEOUT;     /* ~50 us low gap before each bit */
		t = dht_wait(0, DHT_US(150));
		if (t < 0) return DHT_E_BIT_TIMEOUT;
		dht_raw[i >> 3] = (uint8_t)((dht_raw[i >> 3] << 1) | ((uint32_t)t > thresh));
		dht_bits++;
	}

	if ((uint8_t)(dht_raw[0] + dht_raw[1] + dht_raw[2] + dht_raw[3]) != dht_raw[4]) return DHT_E_CHECKSUM;
	return dht_decode(dht_raw, type, t10, h10);
}

/* Short on purpose: flash is tight on the CH32V003. Hints: see FIXES.md. */
static const char *dht_err_text(uint8_t e)
{
	switch (e) {
	case DHT_OK:            return "ok";
	case DHT_E_LINE_LOW:    return "line stuck low";
	case DHT_E_NO_RESPONSE: return "no response";
	case DHT_E_RESPONSE:    return "bad response";
	case DHT_E_BIT_TIMEOUT: return "bit timeout";
	case DHT_E_CHECKSUM:    return "checksum";
	default:                return "out of range";
	}
}

#endif /* DHT_H */
