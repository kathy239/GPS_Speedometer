/* oled_port.c - PagedOLED hardware hooks for the CH32V003 (ch32v003fun): SDA = PC1, SCL = PC2 */
#include "config/config.h"
#include "PagedOLED.h"

void pgo_hal_pins_init(void)
{
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	funPinMode(PIN_SCL, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
}

void    pgo_hal_sda(uint8_t high)     { funDigitalWrite(PIN_SDA, high); }
void    pgo_hal_scl(uint8_t high)     { funDigitalWrite(PIN_SCL, high); }
uint8_t pgo_hal_sda_read(void)        { return funDigitalRead(PIN_SDA) ? 1 : 0; }
void    pgo_hal_delay_us(uint32_t us) { Delay_Us(us); }
void    pgo_hal_delay_ms(uint32_t ms) { Delay_Ms(ms); }

void pgo_hal_sda_release(void)                         /* input with pull-up for the ACK bit */
{
	funPinMode(PIN_SDA, GPIO_CNF_IN_PUPD);
	funDigitalWrite(PIN_SDA, 1);
}

void pgo_hal_sda_drive(void)
{
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
}
