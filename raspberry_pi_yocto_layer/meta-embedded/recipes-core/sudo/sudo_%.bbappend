SUMMARY = "Changing /etc/sudoers file"

do_install:append() {
    sed -i 's/^# *%sudo[[:space:]]*ALL=(ALL:ALL)[[:space:]]*ALL/%sudo ALL=(ALL:ALL) ALL/' ${D}${sysconfdir}/sudoers
}
