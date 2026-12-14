SUMMARY = "Hello Embedded linux application"
DESCRIPTION = "A simple C application built with yocto"
LICENSE = "CLOSED"

SRC_URI = "\
	file://adxl345_read.c \
	file://adxl345_ioctl.h \
	file://adxl345_range.c \
"

S = "${UNPACKDIR}"


do_compile(){
	${CC} ${CFLAGS} ${LDFLAGS} adxl345_read.c -o adxl345_read
	${CC} ${CFLAGS} ${LDFLAGS} adxl345_range.c -o adxl345_range
}

do_install(){
	install -d ${D}${bindir}
	install -m 0755 adxl345_read ${D}${bindir}/adxl345_read
	install -m 0755 adxl345_range ${D}${bindir}/adxl345_range

}
