/* timebase.c - wrap-safe millis from SysTick */
#include "ch32fun.h"
#include "system/timebase.h"

static uint32_t ms_now, tick_last, tick_acc;

void timebase_init(void)
{
	tick_last = SysTick->CNT;
}

uint32_t millis(void)
{
	uint32_t c = SysTick->CNT;
	tick_acc += c - tick_last;
	tick_last = c;
	while (tick_acc >= DELAY_MS_TIME) { tick_acc -= DELAY_MS_TIME; ms_now++; }
	return ms_now;
}
