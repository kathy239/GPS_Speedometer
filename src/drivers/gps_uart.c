/*
 * gps_uart.c - GPS serial port for the ATGM336H (NMEA 9600 baud on USART1, PD5/PD6).
 * Received bytes go to the NmeaGps library (lib/NmeaGps) via gps_rx_char().
 */
#include <stdio.h>
#include "drivers/gps_uart.h"
#include "system/timebase.h"
#include "NmeaGps.h"

/* ------------------------------------------------------------------ */
/*  GPS UART (USART1, RX interrupt into a ring buffer)                 */
/* ------------------------------------------------------------------ */
#define RX_RING 128
static volatile uint8_t rx_ring[RX_RING];
static volatile uint8_t rx_head, rx_tail;

void USART1_IRQHandler(void) INTERRUPT_DECORATOR;
void USART1_IRQHandler(void)
{
	if (USART1->STATR & (USART_STATR_RXNE | USART_STATR_ORE)) {
		uint8_t c = (uint8_t)USART1->DATAR;           /* reading clears RXNE / ORE */
		uint8_t n = (rx_head + 1) & (RX_RING - 1);
		if (n != rx_tail) { rx_ring[rx_head] = c; rx_head = n; }
	}
}

const uint32_t BAUDS[NUM_BAUDS] = { 9600, 38400, 115200, 4800 };
uint8_t baud_idx;

void gps_uart_set_baud(uint32_t baud)
{
	USART1->CTLR1 &= ~USART_CTLR1_UE;
	USART1->BRR = (FUNCONF_SYSTEM_CORE_CLOCK + baud / 2) / baud;
	USART1->CTLR1 |= USART_CTLR1_UE;
}

void gps_uart_begin(void)
{
	RCC->APB2PCENR |= RCC_APB2Periph_USART1;
	funPinMode(PIN_GPS_TX, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP_AF);
	funPinMode(PIN_GPS_RX, GPIO_CNF_IN_PUPD);
	funDigitalWrite(PIN_GPS_RX, 1);                    /* pull-up */
	USART1->CTLR1 = 0; USART1->CTLR2 = 0; USART1->CTLR3 = 0;
	USART1->BRR = (FUNCONF_SYSTEM_CORE_CLOCK + BAUDS[0] / 2) / BAUDS[0];
	USART1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE | USART_CTLR1_RXNEIE;
	NVIC_EnableIRQ(USART1_IRQn);
}

void gps_uart_puts(const char *s)
{
	while (*s) {
		while (!(USART1->STATR & USART_STATR_TXE));
		USART1->DATAR = (uint8_t)*s++;
	}
	while (!(USART1->STATR & USART_STATR_TC));
}

uint8_t raw_echo;

void gps_poll(void)
{
	uint32_t now = millis();
#if DEBUG_CONSOLE
	char chunk[24];
#endif
	uint8_t n = 0;
	while (rx_tail != rx_head) {
		uint8_t c = rx_ring[rx_tail];
		rx_tail = (rx_tail + 1) & (RX_RING - 1);
#if DEBUG_CONSOLE
		if (raw_echo && n < sizeof chunk) chunk[n++] = (char)c;
#endif
		gps_rx_char(c, now);                           /* statistics + NMEA parser (NmeaGps) */
	}
#if DEBUG_CONSOLE
	if (n) _write(0, chunk, n);                        /* raw NMEA echo via the debug wire */
#endif
	(void)n;
}

#if DEBUG_CONSOLE >= 2
/* Send a PCAS command to the GPS (debug console "txtest" / "restore"). */
void gps_send_cmd(const char *body)
{
	char out[40];
	nmea_make_sentence(out, body);
	gps_uart_puts(out);
	printf("MCU TX -> GPS RX: %s", out);
}
#endif /* DEBUG_CONSOLE >= 2 */
