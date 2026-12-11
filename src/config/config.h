/*
 * config.h - pin assignments and build options shared by all modules.
 * Module-specific settings live in that module's header (gps.h, oled.h, speed_filter.h, ...).
 */
#ifndef CONFIG_H
#define CONFIG_H

#include "ch32fun.h"

/* Debug console size (flash is tight on the CH32V003, the console strings + printf are the biggest part):
 *   0 = no console at all (smallest)
 *   1 = lite: status, raw, dht, dummy, help, exit
 *   2 = full: lite + baud, txtest, restore and the dummy satellite table */
#ifndef DEBUG_CONSOLE
#define DEBUG_CONSOLE 1
#endif

/* ------------------------------------------------------------------ */
/*  Pins (CH32V003F4P6, TSSOP-20)                                      */
/* ------------------------------------------------------------------ */
#define PIN_SDA    PC1            /* OLED SDA                               */
#define PIN_SCL    PC2            /* OLED SCL                               */
#define PIN_GPS_TX PD5            /* MCU TX -> GPS RX (USART1 default pins) */
#define PIN_GPS_RX PD6            /* MCU RX <- GPS TX                       */
#define PIN_DHT    PD4            /* DHT11 / DHT22 / DS18B20 data pin       */
#define PIN_K1     PC3
#define PIN_K2     PC4
#define PIN_K3     PC5
#define PIN_K4     PC6

#endif /* CONFIG_H */
