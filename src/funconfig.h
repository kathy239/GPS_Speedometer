#ifndef _FUNCONFIG_H
#define _FUNCONFIG_H

#define CH32V003                1
#define FUNCONF_USE_DEBUGPRINTF 1      /* printf / console over the SWIO programming wire */
#define FUNCONF_USE_UARTPRINTF  0      /* USART1 is used for the GPS */
#define FUNCONF_SYSTICK_USE_HCLK 0     /* SysTick = HCLK/8 = 6 MHz */

#endif
