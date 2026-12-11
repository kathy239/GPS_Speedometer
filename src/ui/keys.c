/* keys.c - debounced keys with long press and auto-repeat */
#include "config/config.h"
#include "ui/keys.h"

static const uint8_t KEY_PINS[NUM_KEYS] = { PIN_K1, PIN_K2, PIN_K3, PIN_K4 };
Key keys[NUM_KEYS];

void keys_init(void)
{
	for (int i = 0; i < NUM_KEYS; i++) {
		keys[i].pin = KEY_PINS[i];
		funPinMode(KEY_PINS[i], GPIO_CNF_IN_PUPD);
		funDigitalWrite(KEY_PINS[i], 1);                /* pull-up */
	}
}

void key_update(Key *k, uint32_t now)
{
	k->ev_press = k->ev_release = k->ev_long = k->ev_repeat = k->ev_release_was_long = 0;
	uint8_t r = !funDigitalRead(k->pin);
	if (r != k->raw) { k->raw = r; k->raw_changed = now; }
	if ((now - k->raw_changed) >= DEBOUNCE_MS && k->raw != k->down) {
		k->down = k->raw;
		if (k->down) { k->ev_press = 1; k->down_at = now; k->last_repeat = now; k->long_fired = 0; }
		else         { k->ev_release = 1; k->ev_release_was_long = k->long_fired; }
	}
	if (k->down) {
		if (!k->long_fired && (now - k->down_at) >= LONG_PRESS_MS) { k->long_fired = 1; k->ev_long = 1; }
		if ((now - k->down_at) >= REPEAT_DELAY_MS && (now - k->last_repeat) >= REPEAT_RATE_MS) {
			k->last_repeat = now; k->ev_repeat = 1;
		}
	}
}
