# AutoTempSensor

DHT11, DHT22 or DS18B20 on **one pin**, with the sensor type detected automatically.

- A 1-Wire reset + ROM read (CRC checked) finds a DS18B20 / DS1822. If nothing answers, the pin is
  read as a DHT, and the DHT11 / DHT22 is told apart from its data.
- After 5 failed reads in a row the type is forgotten and detected again, so sensors can be
  swapped while running.
- DS18B20 conversions never block (start, then read 800 ms later). A DHT read blocks about 25 ms.
- Integer maths only, small enough for a 16 KB CH32V003.
- Only one sensor per program.

## Arduino

```cpp
#include <AutoTempSensor.h>
AutoTempSensor sensor;

void setup() { Serial.begin(115200); sensor.begin(4); }
void loop() {
  if (sensor.update()) {
    Serial.print(sensor.typeName()); Serial.print(' ');
    Serial.println(sensor.temperature(), 1);
  }
}
```

See `examples/ReadTemperature`. Wiring: a DS18B20 needs VDD (no parasite power) and a 4.7 k
pull-up from DATA to VDD; most DHT modules have a pull-up on board.

## Without Arduino (plain C)

Implement the hooks declared in `src/tsa_hal.h` for your data pin (drive low, release with
pull-up, read, a free-running tick counter and its ticks per microsecond, delays, millis,
interrupt off/on), then:

```c
#include "AutoTempSensor.h"
/* in the main loop */
temp_sensor_update(millis());
if (dht_ok) use(dht_temp10, dht_hum10, temp_src_cur);   /* 0.1 C, 0.1 %RH, TSRC_* */
```

`temp_sensor_redetect(now, idle)` detects and reads immediately (blocks up to ~0.85 s).

Settings can be overridden with build flags: `DHT_TYPE` (`DHT_TYPE_AUTO`, `DHT_TYPE_11`,
`DHT_TYPE_22`), `DHT_POLL_MS` (3000), `DHT_STALE_MS` (10000), `SENS_FAIL_REDETECT` (5),
`TSA_FIRST_POLL_MS` (2500).
