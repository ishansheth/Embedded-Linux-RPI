SUMMARY = "GPIO LED platform driver for rasperry pi"
DESCRIPTION = "Learning GPIO descriptor API with platform driver"
LICENSE = "CLOSED"

inherit module

SRC_URI = "\
	file://Makefile \
	file://gpio_led_timer.c \
	file://gpio_button.c \
	file://button_led_trigger.h \
"

S = "${UNPACKDIR}"

RPROVIDES:${PN} += "kernel-module-gpio-led"
RPTOVIDES:${PN} += "kernel-module-gpio-button"

