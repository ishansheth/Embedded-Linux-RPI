SUMMARY = "Hello Embedded linux application"
DESCRIPTION = "A simple C application built with yocto"
LICENSE = "CLOSED"

SRC_URI = "\
	file://hello_embedded.c \
	file://hello_embedded.service \
	file://hello_daemon.c \
"

S = "${UNPACKDIR}"

inherit systemd

SYSTEMD_SERVICE:${PN} = "hello_embedded.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"


do_compile(){
	${CC} ${CFLAGS} ${LDFLAGS} hello_embedded.c -o hello-embedded
	${CC} ${CFLAGS} ${LDFLAGS} hello_daemon.c -o hello_daemon
	
}

do_install(){
	install -d ${D}${bindir}
	install -m 0755 hello-embedded ${D}${bindir}/hello-embedded
        install -m 0755 hello_daemon ${D}${bindir}/hello_daemon


	install -d ${D}${systemd_system_unitdir}
	install -m 0644 hello_embedded.service ${D}${systemd_system_unitdir}/hello_embedded.service

}
