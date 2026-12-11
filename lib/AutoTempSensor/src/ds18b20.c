/* ds18b20.c - DS18B20 / DS1822 1-Wire driver (part of AutoTempSensor) */
#include "tsa_hal.h"
#include "dht.h"
#include "ds18b20.h"

const uint8_t DS_TO_DHT_ERR[4] = { DHT_OK, DHT_E_NO_RESPONSE, DHT_E_CHECKSUM, DHT_E_RANGE };

uint8_t ds_rom[8];
uint8_t ds_fresh = 1;

/* Reset pulse. Returns 1 if a device answered with a presence pulse. */
static uint8_t ow_reset(void)
{
	DHT_LINE_RELEASE();
	OW_DELAY_US(10);
	if (!DHT_LINE_READ()) return 0;          /* line stuck low: short circuit, or no pull-up */
	OW_IRQ_OFF();
	DHT_LINE_LOW();
	OW_DELAY_US(480);
	DHT_LINE_RELEASE();
	OW_DELAY_US(70);
	uint8_t present = DHT_LINE_READ() ? 0 : 1;
	OW_IRQ_ON();
	OW_DELAY_US(410);
	return present;
}

static void ow_write_bit(uint8_t b)
{
	OW_IRQ_OFF();
	DHT_LINE_LOW();
	OW_DELAY_US(b ? 6 : 60);
	DHT_LINE_RELEASE();
	OW_IRQ_ON();
	OW_DELAY_US(b ? 64 : 10);
}

static uint8_t ow_read_bit(void)
{
	OW_IRQ_OFF();
	DHT_LINE_LOW();
	OW_DELAY_US(2);
	DHT_LINE_RELEASE();
	OW_DELAY_US(5);                          /* sample well inside the 15 us window */
	uint8_t r = DHT_LINE_READ() ? 1 : 0;
	OW_IRQ_ON();
	OW_DELAY_US(55);
	return r;
}

static void ow_write_byte(uint8_t v)         /* LSB first */
{
	for (uint8_t i = 0; i < 8; i++) { ow_write_bit(v & 1); v >>= 1; }
}

static uint8_t ow_read_byte(void)
{
	uint8_t v = 0;
	for (uint8_t i = 0; i < 8; i++) v |= (uint8_t)(ow_read_bit() << i);
	return v;
}

/* Dallas CRC-8 (poly x^8+x^5+x^4+1). Over a block that ends with its own CRC byte the result is 0. */
static uint8_t ow_crc8(const uint8_t *d, uint8_t n)
{
	uint8_t crc = 0;
	while (n--) {
		uint8_t b = *d++;
		for (uint8_t i = 0; i < 8; i++) {
			uint8_t mix = (crc ^ b) & 1;
			crc >>= 1;
			if (mix) crc ^= 0x8C;
			b >>= 1;
		}
	}
	return crc;
}

uint8_t ds_probe(void)
{
	if (!ow_reset()) return 0;
	ow_write_byte(0x33);                     /* Read ROM */
	for (uint8_t i = 0; i < 8; i++) ds_rom[i] = ow_read_byte();
	if (ow_crc8(ds_rom, 8) != 0) return 0;
	return ds_rom[0] == 0x28 || ds_rom[0] == 0x22;
}

uint8_t ds_start(void)
{
	if (!ow_reset()) return 0;
	ow_write_byte(0xCC);                     /* Skip ROM */
	ow_write_byte(0x44);                     /* Convert T */
	return 1;
}

uint8_t ds_read(int16_t *t10)
{
	uint8_t sp[9];
	if (!ow_reset()) return DS_E_NO_DEVICE;
	ow_write_byte(0xCC);                     /* Skip ROM */
	ow_write_byte(0xBE);                     /* Read Scratchpad */
	for (uint8_t i = 0; i < 9; i++) sp[i] = ow_read_byte();
	if (ow_crc8(sp, 9) != 0) return DS_E_CRC;

	int32_t raw = (int16_t)(((uint16_t)sp[1] << 8) | sp[0]);    /* 1/16 C per step */
	if (raw == 0x0550 && ds_fresh) return DS_E_RANGE;            /* power-on value: not converted yet */
	ds_fresh = 0;
	int32_t v = raw * 10;
	v = (v + (v >= 0 ? 8 : -8)) / 16;                            /* -> 0.1 C, rounded */
	if (v < -550 || v > 1250) return DS_E_RANGE;
	*t10 = (int16_t)v;
	return DS_E_OK;
}
