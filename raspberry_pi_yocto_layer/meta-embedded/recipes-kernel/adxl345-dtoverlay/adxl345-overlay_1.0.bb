SUMMARY = "ADXL345 Device tree Overlay"
DESCRIPTION = "Device tree overlay ADXL345 accelerometer connected on I2C bus"

LICENSE = "CLOSED"

DEPENDS += "dtc-native"

SRC_URI += "file://adxl345-overlay.dts"

S = "${UNPACKDIR}"

inherit deploy

do_compile() {
	dtc -@ -I dts -O dtb -o adxl345-overlay.dtbo ${UNPACKDIR}/adxl345-overlay.dts
}

do_deploy() {
	install -d ${DEPLOYDIR}
	install -m 0644 ${S}/adxl345-overlay.dtbo ${DEPLOYDIR}/adxl345-overlay.dtbo
}

addtask deploy after do_compile
