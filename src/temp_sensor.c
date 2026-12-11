/* temp_sensor.c - DHT11 / DHT22 / DS18B20 auto-detection and polling */
#include "config.h"
#include "temp_sensor.h"
#include "dht.h"
#include "ds18b20.h"
#include "gps.h"
#include "timebase.h"

uint8_t  dht_ok;
int16_t  dht_temp10, dht_hum10;
uint8_t  dht_err_last = 255;
uint32_t dht_last_ok;
uint8_t  sens_kind, temp_src_cur;

static uint32_t dht_next_poll = 2500;      /* first read 2.5 s after power-up */
static uint8_t  sens_fail;
static uint8_t  ds_busy;                   /* 1 = DS18B20 conversion running */
static uint32_t ds_ready_ms;

static void sensor_good(uint32_t now, uint8_t src)
{
	sens_fail = 0; dht_ok = 1; dht_last_ok = now ? now : 1; temp_src_cur = src;
}

static void sensor_failed(void)
{
	if (++sens_fail >= SENS_FAIL_REDETECT) { sens_fail = 0; sens_kind = SENS_NONE; ds_busy = 0; }
}

static void dht_do_read(uint32_t now)                   /* blocks ~25 ms; the GPS interrupt keeps running */
{
	int16_t t, h;
	uint8_t e = dht_read(DHT_TYPE, &t, &h);
	dht_err_last = e;
	if (e == DHT_OK) {
		dht_temp10 = t; dht_hum10 = h;
		sens_kind = SENS_DHT;
		uint8_t is11 = (DHT_TYPE == DHT_TYPE_AUTO) ? (dht_raw[0] >= 4) : (DHT_TYPE == DHT_TYPE_11);
		sensor_good(now, is11 ? TSRC_DHT11 : TSRC_DHT22);
	} else if (sens_kind == SENS_DHT) {
		sensor_failed();
	}
}

static void ds_finish(uint32_t now)                     /* ~6 ms, called when the conversion is done */
{
	int16_t t = 0;
	uint8_t e = ds_read(&t);
	dht_err_last = DS_TO_DHT_ERR[e];
	if (e == DS_E_OK) { dht_temp10 = t; dht_hum10 = 0; sensor_good(now, TSRC_DS18B20); }
	else              sensor_failed();
}

static void sensor_poll(uint32_t now)
{
	if (sens_kind == SENS_DS18B20 || (sens_kind == SENS_NONE && ds_probe())) {
		if (sens_kind != SENS_DS18B20) { sens_kind = SENS_DS18B20; ds_fresh = 1; }
		if (ds_start()) { ds_busy = 1; ds_ready_ms = now + DS_CONVERT_MS; }
		else            { dht_err_last = DHT_E_NO_RESPONSE; sensor_failed(); }
		return;
	}
	dht_do_read(now);                                   /* a DHT, or nothing connected */
}

void temp_sensor_update(uint32_t now)
{
	if (ds_busy) {
		if ((int32_t)(now - ds_ready_ms) >= 0) { ds_busy = 0; ds_finish(now); }
	} else if ((int32_t)(now - dht_next_poll) >= 0) {
		dht_next_poll = now + DHT_POLL_MS;
		sensor_poll(now);
	}
	if (dht_ok && (now - dht_last_ok) >= DHT_STALE_MS) dht_ok = 0;
}

void sensor_debug(uint32_t now)
{
	ds_busy = 0; sens_fail = 0; sens_kind = SENS_NONE;
	if (ds_probe()) {
		sens_kind = SENS_DS18B20; ds_fresh = 1;
		if (ds_start()) {
			for (int i = 0; i < DS_CONVERT_MS; i++) { Delay_Ms(1); gps_poll(); }
			ds_finish(millis());
		} else dht_err_last = DHT_E_NO_RESPONSE;
	} else {
		dht_do_read(now);
	}
}
