# GPS speedometer for CH32V003F4P6 - ch32v003fun project
# Put this folder inside ch32v003fun/examples/ (or change the include path below), then:
#   make            build
#   make flash      build + flash with a WCH-LinkE (minichlink)
#   make terminal   open the debug console (then type "debug" + Enter)
all : flash

TARGET:=gps_speedometer

# Modules compiled together with $(TARGET).c (PlatformIO picks up every .c under src/ by itself).
# Includes are written relative to src/ (e.g. "ui/display.h"); src/ is on the include path.
ADDITIONAL_C_FILES:=drivers/gps_uart.c drivers/oled_port.c drivers/temp_sensor_port.c \
                    ui/display.c ui/keys.c system/settings.c system/timebase.c

# Libraries in the repo's lib/ folder (PlatformIO finds them there by itself).
# If this src folder sits somewhere else, run: make LIB_DIR=<path to the lib folder>
LIB_DIR?=../lib
GPS_LIB:=$(LIB_DIR)/NmeaGps/src
OLED_LIB:=$(LIB_DIR)/PagedOLED/src
TSA_LIB:=$(LIB_DIR)/AutoTempSensor/src
ADDITIONAL_C_FILES+=$(GPS_LIB)/gps.c $(GPS_LIB)/speed_filter.c $(GPS_LIB)/calendar.c
ADDITIONAL_C_FILES+=$(OLED_LIB)/oled.c $(OLED_LIB)/gfx.c $(OLED_LIB)/font8x8_ascii.c
ADDITIONAL_C_FILES+=$(TSA_LIB)/temp_sensor.c $(TSA_LIB)/dht.c $(TSA_LIB)/ds18b20.c
EXTRA_CFLAGS+=-I$(GPS_LIB) -I$(OLED_LIB) -I$(TSA_LIB)

TARGET_MCU?=CH32V003
include ../../ch32fun/ch32fun.mk

flash : cv_flash
clean : cv_clean
