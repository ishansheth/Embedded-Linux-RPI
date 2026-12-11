SUMMARY = "Custom GPIO LED Device tree Overlay"

DESCRIPTION = "Device tree overlay for GPIO17 LED platform device"



LICENSE = "CLOSED"



DEPENDS += "dtc-native"



SRC_URI += "file://gpio-button-overlay.dts"



S = "${UNPACKDIR}"



inherit deploy



do_compile() {

	dtc -@ -I dts -O dtb -o gpio-button-overlay.dtbo ${UNPACKDIR}/gpio-button-overlay.dts

}



do_deploy() {

	install -d ${DEPLOYDIR}

	install -m 0644 ${S}/gpio-button-overlay.dtbo ${DEPLOYDIR}/gpio-button-overlay.dtbo

}



addtask deploy after do_compile
