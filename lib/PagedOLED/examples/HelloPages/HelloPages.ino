/*
 * HelloPages - a seconds counter on a 0.96" SSD1306 OLED, drawn page by page.
 * Wiring: OLED SDA to SDA_PIN, SCL to SCL_PIN, VCC, GND. No pull-up resistors needed.
 */
#include <PagedOLED.h>

#define SDA_PIN 2
#define SCL_PIN 3

PagedOLED oled;
static char seconds_text[21];

static void draw()
{
	PagedOLED::text(0, 0, "PagedOLED");
	PagedOLED::box(0, 10, 128, 1);                       /* a line under the title */
	PagedOLED::textCentered(24, seconds_text, 3);        /* big number */
	PagedOLED::textCentered(56, "seconds since start");
}

void setup()
{
	Serial.begin(115200);
	if (!oled.begin(SDA_PIN, SCL_PIN)) Serial.println("OLED not found: check SDA, SCL, power");
}

void loop()
{
	static unsigned long last;
	if (millis() - last >= 200) {
		last = millis();
		if (!oled.found()) { oled.retry(); return; }
		snprintf(seconds_text, sizeof seconds_text, "%lu", (unsigned long)(millis() / 1000));
		oled.refresh(draw);                              /* only changed pages are sent */
	}
}
