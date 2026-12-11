/* speed_filter.h - speed filter: median -> smoothing -> standing detection -> stable digit.
 * Speeds are in units of 0.1 km/h. */
#ifndef SPEED_FILTER_H
#define SPEED_FILTER_H

#include <stdint.h>

#define SPEED_MEDIAN_N      5      /* median of the last N raw readings        */
#define SPEED_ALPHA_SLOW    35     /* smoothing %, below SPEED_FAST            */
#define SPEED_ALPHA_FAST    60     /* smoothing %, above SPEED_FAST            */
#define SPEED_FAST          150    /* 15.0 km/h                                */
#define SPEED_STOP          20     /* 2.0 km/h: median below = standing        */
#define SPEED_GO            30     /* 3.0 km/h: smoothed above = moving        */
#define SPEED_STOP_COUNT    3      /* consecutive readings to declare standing */
#define SPEED_GO_COUNT      2      /* consecutive readings to declare moving   */
#define SPEED_DIGIT_HYST    7      /* 0.7 km/h: shown digit changes after this */

typedef struct {
	int16_t buf[SPEED_MEDIAN_N];
	uint8_t count, idx, low_run, high_run, standing;
	int16_t raw, smooth, out, shown_dkmh;   /* 0.1 km/h */
	int16_t shown;                          /* stable integer km/h */
} SpeedFilter;

extern SpeedFilter filt;

void filter_reset(void);
void filter_add(int16_t r);                 /* add one raw reading, 0.1 km/h */

#endif /* SPEED_FILTER_H */
