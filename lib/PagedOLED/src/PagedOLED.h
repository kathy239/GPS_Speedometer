/*
 * PagedOLED - SSD1306 128x64 OLED over bit-banged push-pull I2C, drawn page by page.
 * Needs no frame buffer (128 bytes of RAM for the page) and no I2C pull-ups, and only sends
 * the pages that changed, so redraws do not flicker.
 *
 * C API (any platform): oled.h + gfx.h, with hardware hooks from pgo_hal.h that you implement.
 * Arduino: the hooks are provided for you; use the PagedOLED class below.
 * One display per program.
 */
#ifndef PAGED_OLED_H
#define PAGED_OLED_H

#include "pgo_hal.h"
#include "oled.h"
#include "gfx.h"
#include "font8x8_ascii.h"

#if defined(__cplusplus) && defined(ARDUINO)
class PagedOLED {
public:
	/* Probe 0x3C then 0x3D, initialise, flash all pixels for 0.4 s. Returns true if found. */
	bool begin(uint8_t sda_pin, uint8_t scl_pin);
	bool found() const { return oled_ok != 0; }
	bool retry()       { oled_init(); return found(); }      /* e.g. OLED powered up late */

	/* Redraw: draw() is called once per page and must draw the whole screen with the
	 * functions below. Only changed pages are sent; force = send every page. */
	void refresh(void (*draw)(void), bool force = false);

	static void box(int x, int y, int w, int h, bool on = true)                 { gfx_box(x, y, w, h, on); }
	static void text(int x, int y, const char *s, int scale = 1, bool on = true) { gfx_text(x, y, s, scale, on); }
	static void textCentered(int y, const char *s, int scale = 1, bool on = true) { gfx_text_centered(y, s, scale, on); }
	static int  textWidth(const char *s, int scale = 1)                          { return gfx_width(s, scale); }
};
#endif

#endif /* PAGED_OLED_H */
