/*
 * gfx.h - tiny page-based renderer for 128x64 monochrome OLEDs (part of PagedOLED).
 *
 * There is no 1 KB frame buffer: gfx_refresh() calls your draw function once per 8-pixel-high
 * page with a 128-byte buffer, and sends a page to the OLED only if its pixels changed. Draw
 * with gfx_box() / gfx_text() using full-screen coordinates; whatever falls outside the current
 * page is clipped. The draw function must draw the same picture every time it is called.
 */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_WIDTH   128
#define GFX_HEIGHT  64

typedef void (*gfx_draw_fn)(const void *ctx);

void gfx_box(int x, int y, int w, int h, int color);                  /* filled box, color 1 = on */
int  gfx_width(const char *s, int scale);                             /* pixel width of a string  */
void gfx_text(int x, int y, const char *s, int scale, int color);     /* 8x8 font x scale         */
void gfx_text_centered(int y, const char *s, int scale, int color);

/* Render all 8 pages with draw(ctx) and send the changed ones. force = resend every page.
 * idle (may be NULL) is called after each page, e.g. to keep draining a UART. */
void gfx_refresh(gfx_draw_fn draw, const void *ctx, uint8_t force, void (*idle)(void));

#ifdef __cplusplus
}
#endif

#endif /* GFX_H */
