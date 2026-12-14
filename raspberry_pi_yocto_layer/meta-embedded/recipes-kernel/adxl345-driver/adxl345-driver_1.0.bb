SUMMARY = "ADXL345 Accelerometer I2C driver"
DESCRIPTION = "Custom ADXL345 driver to read the data of accelerometer"
LICENSE = "CLOSED"

SRC_URI = "\
	file://adxl345.c \
	file://adxl345_ioctl.h \
	file://Makefile \
"

S = "${UNPACKDIR}"

inherit module

RPROVIDES:${PN} += "kernel-module-adxl345"
