# NmeaGps

Small, integer-only NMEA GPS parser for speedometers and clocks (fits a 16 KB CH32V003).

- **RMC + GGA:** speed, UTC date and time (valid even before a position fix), fix, satellites, HDOP.
- **Checksums** on every sentence, with pass/fail counts.
- **Corrupt-data detector:** flags a wrong baud rate or a noisy line.
- **Speed filter:** median of 5, adaptive smoothing, standing-still detection (shows 0, not
  GPS drift), and a hysteresis so the shown km/h digit does not flicker.
- One receiver per program.

## Arduino

```cpp
#include <NmeaGps.h>
NmeaGps gps_rx;

void setup() { Serial1.begin(9600); gps_rx.begin(Serial1); }
void loop() {
  gps_rx.update();
  if (gps_rx.fix()) { /* gps_rx.speedKmh(), gps_rx.satellites() */ }
}
```

See `examples/Speedometer`.

## Without Arduino (plain C)

No hardware hooks are needed: pass every received byte to the parser.

```c
#include "NmeaGps.h"
gps_init(); filter_reset(); corrupt_window_reset(millis());
/* for each byte from the UART (e.g. drained from an interrupt ring buffer): */
gps_rx_char(c, millis());
/* in the main loop: */
corrupt_update(now);
gps_speed_update(now);                 /* runs the speed filter */
/* filt.shown = stable km/h, gps.epoch = UTC seconds since 1970, gps.sats, data_corrupt */
```

Settings (`GPS_STALE_MS`, `TIME_STALE_MS`, `CORRUPT_WINDOW_MS`, `SPEED_*`) can be overridden with
build flags.
