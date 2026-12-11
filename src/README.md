# GPS Speedometer + Clock — CH32V003F4P6

A GPS speedometer and clock for the **CH32V003F4P6**, built with
[ch32v003fun](https://github.com/cnlohr/ch32v003fun).

- **GPS:** ATGM336H, NMEA at 9600 baud (USART1)
- **Display:** SSD1306 128×64 OLED over I2C (bit-banged, push-pull, so no
  pull-ups needed), drawn page by page
- **Temperature:** DHT11 / DHT22 sensor
- **Keys:** four push-buttons (K1–K4)

## Wiring

CH32V003F4P6, TSSOP-20 package:

| Connection | Pin | Notes                                          |
| ---------- | --- | ---------------------------------------------- |
| GPS TX     | PD6 | USART1 RX                                      |
| GPS RX     | PD5 | USART1 TX                                      |
| OLED SDA   | PC1 | Bit-banged I2C, push-pull — no pull-ups needed |
| OLED SCL   | PC2 | Bit-banged I2C, push-pull — no pull-ups needed |
| K1         | PC3 | Other side of the key to GND                   |
| K2         | PC4 | Other side of the key to GND                   |
| K3         | PC5 | Other side of the key to GND                   |
| K4         | PC6 | Other side of the key to GND                   |
| DHT data   | PD4 | DHT11 / DHT22 data pin                         |

> **PD1 is SWIO** (programming / debug) — keep it free.
> **PD7 is NRST** by default.

## Keys

| Key              | Action                                                                                                     |
| ---------------- | ---------------------------------------------------------------------------------------------------------- |
| K1               | Speed screen                                                                                               |
| K2               | Local time screen                                                                                          |
| K2 (long press)  | Enter / leave time-adjust mode (settings save on leave)                                                    |
| K3 / K4          | Increment / decrement the **standard** UTC offset in time-adjust mode, in 30-minute steps (hold to repeat) |
| K2 (short press) | In time-adjust mode, toggle automatic Australian daylight saving                                           |
| K4               | Temperature screen (outside time-adjust mode)                                                              |

## Daylight saving

The stored offset is the **standard-time** offset (Adelaide = UTC+9:30).
With automatic DST on, one hour is added from the **first Sunday of
October at 02:00 standard time** until the **first Sunday of April at
02:00 standard time** — the rule used in SA, NSW, VIC, TAS and ACT.

Switch automatic DST off for QLD, WA and NT.

## Display behaviour

- **Good fix and clean data:** the display shows only the speed number,
  or only the time.
- **Fix lost or data corrupt:** the full screen returns, with titles,
  satellite information and status messages.

## Source layout

| File                         | Contents                                                              |
| ---------------------------- | --------------------------------------------------------------------- |
| `gps_speedometer.c`          | Application: screen selection, keys handling, dummy test mode, debug console, `main()` |
| `config/config.h`            | Pin assignments and the `DEBUG_CONSOLE` build option                  |
| `drivers/gps_uart.c/.h`      | GPS serial port: USART1 interrupt + ring buffer, baud rates, feeds NmeaGps |
| `drivers/oled_port.c`        | I2C pin hooks (PC1/PC2) for PagedOLED                                 |
| `drivers/temp_sensor_port.c` | Sensor pin hooks (PD4) for AutoTempSensor                             |
| `ui/display.c/.h`            | Screen layouts (`Snap`), drawn with PagedOLED                         |
| `ui/keys.c/.h`               | Debounced keys with long press and auto-repeat                        |
| `system/settings.c/.h`       | UTC offset, automatic DST, flash storage                              |
| `system/timebase.c/.h`       | `millis()` from SysTick                                               |

`funconfig.h` (ch32v003fun settings) stays in `src/`, where the framework looks for it.
Includes are written relative to `src/`, e.g. `#include "ui/display.h"`.

Libraries in `../lib` (each also works as an Arduino library, with an example):

| Library          | Contents                                                                  |
| ---------------- | ------------------------------------------------------------------------- |
| `NmeaGps`        | NMEA parser (RMC/GGA), receive statistics, corrupt-data detector, speed filter, calendar maths |
| `PagedOLED`      | SSD1306 driver over bit-banged I2C, page renderer, 8x8 font               |
| `AutoTempSensor` | DHT11 / DHT22 / DS18B20 auto-detection and drivers                        |

Headers hold only declarations, types and macros; all code is in the `.c` files.
PlatformIO compiles every `.c` under `src/` and finds the libraries in `lib/`; the Makefile lists all files in `ADDITIONAL_C_FILES`.

## Build and flash

```sh
make build   # build only
make flash   # flash via WCH-LinkE (needs minichlink)
```

## Debug console

Debug output is silent by default. The CH32V003 has no USB, so the
console runs over the programming wire: connect a WCH-LinkE and run

```sh
minichlink -T
```

then type `debug` and press Enter.

Available commands:

```
status  raw  baud  txtest  restore  dummy  help  exit
```
