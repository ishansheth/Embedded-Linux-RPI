SUMMARY = "Simple GPIO learning kernel module"
DESCRIPTION = "A basic Linux kernel module for GPIO driver learning"
LICENSE = "CLOSED"

SRC_URI = " \
    file://gpio_driver.c \
    file://Makefile \
"

S = "${UNPACKDIR}"

MAKE_TARGETS = "all"

inherit module

#RPROVIDES:${PN} += "kernel-module-gpio-driver"
