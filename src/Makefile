# GPS speedometer for CH32V003F4P6 - ch32v003fun project
# Put this folder inside ch32v003fun/examples/ (or change the include path below), then:
#   make            build
#   make flash      build + flash with a WCH-LinkE (minichlink)
#   make terminal   open the debug console (then type "debug" + Enter)
all : flash

TARGET:=gps_speedometer

# Modules compiled together with $(TARGET).c (PlatformIO picks up every .c in src/ by itself)
ADDITIONAL_C_FILES:=gps.c speed_filter.c oled.c display.c font8x8_ascii.c \
                    temp_sensor.c dht.c ds18b20.c settings.c keys.c timebase.c calendar.c

TARGET_MCU?=CH32V003
include ../../ch32fun/ch32fun.mk

flash : cv_flash
clean : cv_clean
