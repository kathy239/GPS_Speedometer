/* oled.c - SSD1306 driver over bit-banged I2C (PC1 = SDA, PC2 = SCL) */
#include "config.h"
#include "oled.h"

#define SDA_HI() funDigitalWrite(PIN_SDA, 1)
#define SDA_LO() funDigitalWrite(PIN_SDA, 0)
#define SCL_HI() funDigitalWrite(PIN_SCL, 1)
#define SCL_LO() funDigitalWrite(PIN_SCL, 0)
#define I2C_DLY() Delay_Us(1)

/* Both lines are driven push-pull, so the bus works even if the OLED board has no pull-up
 * resistors. SDA is only released (input) for the ACK clock so the OLED can answer. */
uint8_t  oled_addr = OLED_ADDR_A;
uint8_t  oled_ok;
uint32_t i2c_nacks;

static void i2c_pins_idle(void)
{
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	funPinMode(PIN_SCL, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	SDA_HI(); SCL_HI();
}

static void i2c_start(void) { SDA_HI(); SCL_HI(); I2C_DLY(); SDA_LO(); I2C_DLY(); SCL_LO(); }
static void i2c_stop(void)  { SDA_LO(); I2C_DLY(); SCL_HI(); I2C_DLY(); SDA_HI(); I2C_DLY(); }

static uint8_t i2c_write(uint8_t b)     /* returns 1 if the byte was acknowledged */
{
	for (uint8_t i = 0; i < 8; i++) {
		if (b & 0x80) SDA_HI(); else SDA_LO();
		b <<= 1;
		I2C_DLY(); SCL_HI(); I2C_DLY(); SCL_LO();
	}
	funPinMode(PIN_SDA, GPIO_CNF_IN_PUPD);             /* release SDA for the ACK bit */
	funDigitalWrite(PIN_SDA, 1);
	I2C_DLY(); SCL_HI(); I2C_DLY();
	uint8_t ack = !funDigitalRead(PIN_SDA);
	SCL_LO();
	funPinMode(PIN_SDA, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
	if (!ack) i2c_nacks++;
	return ack;
}

static uint8_t i2c_probe(uint8_t addr)
{
	i2c_start();
	uint8_t ack = i2c_write(addr);
	i2c_stop();
	return ack;
}

static void oled_cmd(uint8_t c)
{
	i2c_start(); i2c_write(oled_addr); i2c_write(0x00); i2c_write(c); i2c_stop();
}

void oled_init(void)
{
	static const uint8_t seq[] = {
		0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x02,
		0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
	};
	i2c_pins_idle();
	Delay_Ms(100);                                      /* let the OLED power up */

	oled_ok = 0;
	if      (i2c_probe(OLED_ADDR_A)) { oled_addr = OLED_ADDR_A; oled_ok = 1; }
	else if (i2c_probe(OLED_ADDR_B)) { oled_addr = OLED_ADDR_B; oled_ok = 1; }
	if (!oled_ok) return;                               /* main loop retries every second */

	for (uint8_t i = 0; i < sizeof seq; i++) oled_cmd(seq[i]);

	oled_cmd(0xA5);                                     /* power-on test: every pixel lit ... */
	Delay_Ms(400);
	oled_cmd(0xA4);                                     /* ... then back to normal            */
}

/* Page write in ONE I2C transaction: command bytes use control byte 0x80, the data stream 0x40. */
uint8_t oled_send_page(uint8_t page, const uint8_t data[OLED_WIDTH])
{
	i2c_start();
	uint8_t ok = i2c_write(oled_addr);
	i2c_write(0x80); i2c_write(0xB0 | page);
	i2c_write(0x80); i2c_write(OLED_COL_OFFSET & 0x0F);
	i2c_write(0x80); i2c_write(0x10 | (OLED_COL_OFFSET >> 4));
	i2c_write(0x40);
	for (uint8_t i = 0; i < OLED_WIDTH; i++) i2c_write(data[i]);
	i2c_stop();
	return ok;
}
