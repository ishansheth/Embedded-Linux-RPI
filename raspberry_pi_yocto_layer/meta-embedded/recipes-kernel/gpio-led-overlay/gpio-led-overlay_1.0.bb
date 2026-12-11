SUMMARY = "Custom GPIO LED Device tree Overlay"
DESCRIPTION = "Device tree overlay for GPIO17 LED platform device"

LICENSE = "CLOSED"

DEPENDS += "dtc-native"

SRC_URI += "file://gpio-led-overlay.dts"

S = "${UNPACKDIR}"

inherit deploy

do_compile() {
	dtc -@ -I dts -O dtb -o gpio-led-overlay.dtbo ${UNPACKDIR}/gpio-led-overlay.dts
}

do_deploy() {
	install -d ${DEPLOYDIR}
	install -m 0644 ${S}/gpio-led-overlay.dtbo ${DEPLOYDIR}/gpio-led-overlay.dtbo
}

addtask deploy after do_compile


