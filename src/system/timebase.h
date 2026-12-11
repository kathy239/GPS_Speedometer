/* timebase.h - wrap-safe millisecond counter derived from SysTick */
#ifndef TIMEBASE_H
#define TIMEBASE_H

#include <stdint.h>

void     timebase_init(void);      /* call once after SystemInit() */
uint32_t millis(void);

#endif /* TIMEBASE_H */
