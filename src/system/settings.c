/* settings.c - UTC offset + auto-DST flag in flash (one 64-byte page) */
#include "ch32fun.h"
#include "system/settings.h"
#include "NmeaGps.h"                /* calendar maths (lib/NmeaGps) */

int     offset_min = DEFAULT_OFFSET;
uint8_t dst_auto   = 1;

/* Day number (days since 1970-01-01) of the first Sunday of a month. 1970-01-01 was a Thursday. */
static int32_t first_sunday(int y, int m)
{
	int32_t d = days_from_civil(y, m, 1);
	int wd = (int)((d + 4) % 7);                 /* 0 = Sunday */
	if (wd < 0) wd += 7;
	return d + (7 - wd) % 7;
}

/* DST (SA, NSW, VIC, TAS, ACT): first Sunday of October 02:00 standard time
 * until first Sunday of April 02:00 standard time. */
uint8_t au_dst_active(uint32_t utc_epoch)
{
	uint32_t t = utc_epoch + (uint32_t)(int32_t)(offset_min * 60);   /* local standard time */
	int y, m, d;
	civil_from_days((int32_t)(t / 86400u), &y, &m, &d);
	uint32_t end   = (uint32_t)first_sunday(y, 4)  * 86400u + 7200u;
	uint32_t start = (uint32_t)first_sunday(y, 10) * 86400u + 7200u;
	return !(t >= end && t < start);             /* DST outside the April..October winter window */
}

int effective_offset(uint32_t utc_epoch)
{
	return offset_min + ((dst_auto && au_dst_active(utc_epoch)) ? 60 : 0);
}

void cfg_load(void)
{
	uint32_t w = *(volatile uint32_t *)CFG_ADDR;
	if ((w >> 16) == CFG_MAGIC) {
		offset_min = (int)(int8_t)(w & 0xFF) * 30;
		dst_auto   = (w >> 8) & 1;
	}
}

void cfg_save(void)
{
	uint32_t word = ((uint32_t)CFG_MAGIC << 16) | ((uint32_t)(dst_auto & 1) << 8)
	              | (uint8_t)(int8_t)(offset_min / 30);
	volatile uint32_t *ptr = (volatile uint32_t *)CFG_ADDR;
	if (*ptr == word) return;                          /* nothing changed: spare the flash */

	__disable_irq();
	FLASH->KEYR = FLASH_KEY1;  FLASH->KEYR = FLASH_KEY2;
	FLASH->MODEKEYR = FLASH_KEY1;  FLASH->MODEKEYR = FLASH_KEY2;

	FLASH->CTLR = CR_PAGE_ER;                          /* erase the page */
	FLASH->ADDR = (uint32_t)CFG_ADDR;
	FLASH->CTLR = CR_STRT_Set | CR_PAGE_ER;
	while (FLASH->STATR & FLASH_STATR_BSY);

	FLASH->CTLR = CR_PAGE_PG;                          /* program the page */
	FLASH->CTLR = CR_BUF_RST | CR_PAGE_PG;
	FLASH->ADDR = (uint32_t)CFG_ADDR;
	while (FLASH->STATR & FLASH_STATR_BSY);
	for (int i = 0; i < 16; i++) {
		ptr[i] = (i == 0) ? word : 0xFFFFFFFFu;
		FLASH->CTLR = CR_PAGE_PG | FLASH_CTLR_BUF_LOAD;
		while (FLASH->STATR & FLASH_STATR_BSY);
	}
	FLASH->CTLR = CR_PAGE_PG | CR_STRT_Set;
	while (FLASH->STATR & FLASH_STATR_BSY);
	FLASH->CTLR = CR_LOCK_Set;
	__enable_irq();
}
