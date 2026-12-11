# PagedOLED

SSD1306 128x64 OLED (0.96") over bit-banged I2C, drawn **page by page**.

- No 1 KB frame buffer: your draw function is called once per 8-pixel-high page with a
  128-byte buffer, so it fits small chips (CH32V003, ATtiny, ATmega328).
- Only pages whose pixels changed are sent, so redraws do not flicker.
- Both I2C lines are driven push-pull, so the OLED board needs **no pull-up resistors**.
- Probes address 0x3C, then 0x3D. Set `OLED_COL_OFFSET=2` for an SH1106 (1.3") controller.
- 8x8 ASCII font, scalable by whole numbers; colons are drawn narrow for clocks.
- One display per program.

## Arduino

```cpp
#include <PagedOLED.h>
PagedOLED oled;

void draw() { PagedOLED::textCentered(24, "Hello", 3); }

void setup() { oled.begin(2, 3); }        // SDA pin, SCL pin
void loop()  { oled.refresh(draw); delay(200); }
```

The draw function must draw the whole screen the same way each time it is called (it runs
8 times per refresh). See `examples/HelloPages`.

## Without Arduino (plain C)

Implement the hooks in `src/pgo_hal.h` (pins init, SDA/SCL level, SDA release/drive/read,
delays), then:

```c
#include "PagedOLED.h"
static void draw(const void *ctx) { gfx_text_centered(24, "Hello", 3, 1); }
oled_init();                                   /* sets oled_ok */
gfx_refresh(draw, NULL, 0, NULL);
```

`gfx_refresh(draw, ctx, force, idle)` passes `ctx` to `draw` and calls `idle` after each page.
