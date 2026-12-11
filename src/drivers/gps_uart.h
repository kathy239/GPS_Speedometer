/* gps_uart.h - GPS serial port on USART1 (RX interrupt into a ring buffer), feeding the NmeaGps library */
#ifndef GPS_UART_H
#define GPS_UART_H

#include <stdint.h>
#include "config/config.h"

#define NUM_BAUDS 4

extern const uint32_t BAUDS[NUM_BAUDS];      /* baud rates the debug console cycles through ("baud") */
extern uint8_t  baud_idx;
extern uint8_t  raw_echo;                    /* 1 = echo raw NMEA to the debug console */

void gps_uart_begin(void);
void gps_uart_set_baud(uint32_t baud);
void gps_uart_puts(const char *s);
void gps_poll(void);                         /* drain the RX ring buffer into the NMEA parser */

#if DEBUG_CONSOLE >= 2
void gps_send_cmd(const char *body);         /* body without '$' and '*CS' */
#endif

#endif /* GPS_UART_H */
