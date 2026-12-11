/* speed_filter.c - median -> smoothing -> standing detection -> stable digit (part of NmeaGps) */
#include <string.h>
#include "speed_filter.h"
#include "gps.h"

SpeedFilter filt;

void filter_reset(void)
{
	memset(&filt, 0, sizeof filt);
	filt.standing = 1;
}

void filter_add(int16_t r)
{
	filt.raw = r;
	filt.buf[filt.idx] = r;
	filt.idx = (filt.idx + 1) % SPEED_MEDIAN_N;
	if (filt.count < SPEED_MEDIAN_N) filt.count++;

	int16_t tmp[SPEED_MEDIAN_N] = {0};
	for (int i = 0; i < filt.count; i++) tmp[i] = filt.buf[i];
	for (int i = 1; i < filt.count; i++) {            /* insertion sort */
		int16_t x = tmp[i];
		int j = i - 1;
		while (j >= 0 && tmp[j] > x) { tmp[j + 1] = tmp[j]; j--; }
		tmp[j + 1] = x;
	}
	int16_t med = tmp[filt.count / 2];

	int alpha = (med > SPEED_FAST) ? SPEED_ALPHA_FAST : SPEED_ALPHA_SLOW;
	if (filt.count == 1) filt.smooth = med;
	else filt.smooth += (int16_t)(((int)med - filt.smooth) * alpha / 100);

	if (filt.standing) {
		if (filt.smooth > SPEED_GO) {
			if (++filt.high_run >= SPEED_GO_COUNT) { filt.standing = 0; filt.high_run = 0; }
		} else filt.high_run = 0;
	} else {
		if (med < SPEED_STOP) {
			if (++filt.low_run >= SPEED_STOP_COUNT) { filt.standing = 1; filt.low_run = 0; filt.smooth = 0; }
		} else filt.low_run = 0;
	}

	if (filt.standing) { filt.out = 0; filt.shown_dkmh = 0; filt.shown = 0; }
	else {
		filt.out = filt.smooth;
		int d = (int)filt.out - filt.shown_dkmh;
		if (d < 0) d = -d;
		if (d >= SPEED_DIGIT_HYST || filt.shown == 0) {
			filt.shown_dkmh = filt.out;
			filt.shown = (filt.out + 5) / 10;
		}
	}
}

uint8_t gps_speed_update(uint32_t now)
{
	if (!gps_fix(now)) { filter_reset(); gps.speed_new = 0; return 0; }   /* no fix: forget old readings */
	if (gps.speed_new) { gps.speed_new = 0; filter_add(gps.speed_dkmh); return 1; }
	return 0;
}
