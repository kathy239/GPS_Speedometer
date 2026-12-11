/*
 * gfx.c - page-based renderer (part of PagedOLED).
 * The OLED is drawn 8 pixel rows (one page) at a time, so no 1 KB frame buffer is needed.
 */
#include <string.h>
#include "gfx.h"
#include "oled.h"
#include "font8x8_ascii.h"

/* ------------------------------------------------------------------ */
/*  Page renderer: the screen is drawn one 8-row page at a time        */
/* ------------------------------------------------------------------ */
static uint8_t pg_buf[OLED_WIDTH];
static int     pg_y0;                     /* first pixel row of the current page */

void gfx_box(int x, int y, int w, int h, int color)
{
	int lo = y > pg_y0 ? y : pg_y0;
	int hi = (y + h) < (pg_y0 + 8) ? (y + h) : (pg_y0 + 8);
	if (lo >= hi) return;
	uint8_t mask = (uint8_t)(((1u << (hi - lo)) - 1u) << (lo - pg_y0));
	for (int xx = x; xx < x + w; xx++) {
		if (xx < 0 || xx >= 128) continue;
		if (color) pg_buf[xx] |= mask; else pg_buf[xx] &= (uint8_t)~mask;
	}
}

static int gfx_advance(char ch, int scale) { return (ch == ':' ? 4 : 8) * scale; }

int gfx_width(const char *s, int scale)
{
	int w = 0;
	while (*s) w += gfx_advance(*s++, scale);
	return w;
}

/* Text with the 8x8 font scaled up by an integer factor. Colons are drawn narrow. */
void gfx_text(int x, int y, const char *s, int scale, int color)
{
	for (; *s; s++) {
		unsigned char ch = (unsigned char)*s;
		int adv = gfx_advance(ch, scale);
		if (ch < 32 || ch > 126) ch = '?';
		const uint8_t *g = &font8x8[(ch - 32) * 8];
		int gx = x - (ch == ':' ? scale : 0);
		for (int r = 0; r < 8; r++) {
			int ys = y + r * scale, ye = ys + scale;
			if (ye <= pg_y0 || ys >= pg_y0 + 8) continue;
			uint8_t bits = g[r];
			if (!bits) continue;
			for (int c = 0; c < 8; c++)
				if (bits & (0x80 >> c))
					gfx_box(gx + c * scale, ys, scale, scale, color);
		}
		x += adv;
	}
}

void gfx_text_centered(int y, const char *s, int scale, int color)
{
	gfx_text((128 - gfx_width(s, scale)) / 2, y, s, scale, color);
}

/* ------------------------------------------------------------------ */
/*  Refresh: render each page, send it only if it changed              */
/* ------------------------------------------------------------------ */
/* Only pages whose pixels changed are sent (a hash of each rendered page is remembered), so a
 * redraw never rewrites the parts of the screen that stay the same. That removes the flicker.
 * `force` resends everything (after power-up, or periodically as a safety net in case the OLED
 * ever glitches and loses its contents). */
static uint32_t page_hash[OLED_PAGES];
static uint8_t  page_valid;                             /* bit n set = page_hash[n] is what the OLED shows */

static uint32_t hash_page(void)                         /* FNV-1a */
{
	uint32_t h = 2166136261u;
	for (uint8_t i = 0; i < 128; i++) h = (h ^ pg_buf[i]) * 16777619u;
	return h;
}

void gfx_refresh(gfx_draw_fn draw, const void *ctx, uint8_t force, void (*idle)(void))
{
	if (force) page_valid = 0;
	for (uint8_t pg = 0; pg < OLED_PAGES; pg++) {
		memset(pg_buf, 0, sizeof pg_buf);
		pg_y0 = pg * 8;
		draw(ctx);
		uint32_t h = hash_page();
		if (!(page_valid & (1u << pg)) || h != page_hash[pg]) {
			if (oled_send_page(pg, pg_buf)) { page_hash[pg] = h; page_valid |= (uint8_t)(1u << pg); }
		}
		if (idle) idle();
	}
}
