/* font8x8_ascii.h - 8x8 bitmap font, ASCII 32..126. The table lives in font8x8_ascii.c. */
#ifndef FONT8X8_ASCII_H
#define FONT8X8_ASCII_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FONT8X8_GLYPHS 95                       /* characters 32..126 */

extern const uint8_t font8x8[FONT8X8_GLYPHS * 8];

#ifdef __cplusplus
}
#endif

#endif /* FONT8X8_ASCII_H */
