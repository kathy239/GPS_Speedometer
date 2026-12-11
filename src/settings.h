/*
 * settings.h - UTC offset + automatic Australian daylight saving, saved in flash (one 64-byte page).
 * The stored offset is the STANDARD-time offset (Adelaide = +9:30). With auto-DST on, one hour is
 * added from the first Sunday of October 02:00 standard time until the first Sunday of April
 * 02:00 standard time (SA, NSW, VIC, TAS, ACT rule).
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>

#define DEFAULT_OFFSET    570         /* UTC+9:30 (Adelaide STANDARD time) */
#define CFG_ADDR          0x08003FC0u /* last 64-byte flash page holds the UTC offset + DST flag */
#define CFG_MAGIC         0xA55Bu     /* new magic: old saved offsets were DST-inclusive, so ignore them */

extern int     offset_min;            /* STANDARD-time offset, minutes */
extern uint8_t dst_auto;              /* 1 = apply Australian DST automatically */

uint8_t au_dst_active(uint32_t utc_epoch);     /* 1 = daylight saving in force at this UTC time */
int     effective_offset(uint32_t utc_epoch);  /* offset_min + 60 when DST applies */
void    cfg_load(void);
void    cfg_save(void);                        /* writes flash only if something changed */

#endif /* SETTINGS_H */
