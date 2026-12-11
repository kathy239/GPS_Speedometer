/* oled.h - SSD1306 128x64 OLED driver: bit-banged I2C (push-pull, no pull-ups needed), page mode */
#ifndef OLED_H
#define OLED_H

#include <stdint.h>

#define OLED_ADDR_A       0x78      /* 0x3C << 1 (tried first)  */
#define OLED_ADDR_B       0x7A      /* 0x3D << 1 (tried second) */
#define OLED_COL_OFFSET   0         /* set to 2 for an SH1106 (1.3") controller */
#define OLED_WIDTH        128
#define OLED_PAGES        8         /* 8 pages of 8 pixel rows */

extern uint8_t  oled_addr;          /* I2C address in use (8-bit form)            */
extern uint8_t  oled_ok;            /* 1 = the OLED answered (ACK) at oled_addr   */
extern uint32_t i2c_nacks;          /* bytes that were not acknowledged           */

void    oled_init(void);            /* probe both addresses, init, lamp test; sets oled_ok */
uint8_t oled_send_page(uint8_t page, const uint8_t data[OLED_WIDTH]);   /* 1 = acknowledged */

#endif /* OLED_H */
