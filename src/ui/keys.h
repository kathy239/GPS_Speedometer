/* keys.h - four push-buttons (K1..K4 to GND, internal pull-ups): debounce, long press, auto-repeat */
#ifndef KEYS_H
#define KEYS_H

#include <stdint.h>

#define NUM_KEYS          4
#define LONG_PRESS_MS     800
#define DEBOUNCE_MS       25
#define REPEAT_DELAY_MS   500
#define REPEAT_RATE_MS    120

typedef struct {
	uint8_t  pin, down, raw, long_fired;
	uint32_t raw_changed, down_at, last_repeat;
	uint8_t  ev_press, ev_release, ev_long, ev_repeat, ev_release_was_long;   /* events of the last update */
} Key;

extern Key keys[NUM_KEYS];

void keys_init(void);
void key_update(Key *k, uint32_t now);

#endif /* KEYS_H */
