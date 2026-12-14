SUMMARY = "Custom Embedded Linux learning image"
DESCRIPTION = "Embedded Linux image with custom applications"

require recipes-core/images/core-image-minimal.bb

inherit extrausers

IMAGE_INSTALL:append = "\
	sudo \
	hello-embedded \
	rust-hello \
	adxl345-app \
	gpio-driver \
	python3 \
	opencv \
	v4l-utils \
	kernel-module-uvcvideo-6.18.33-v8 \
	kernel-module-adxl345 \
"

EXTRA_USERS_PARAMS = "\
useradd -m -s /bin/sh developer; \
usermod -aG sudo developer;\
usermod -p '\$6\$NfOkdOnB9oA5phA5\$28tXUACzsHPsFsCRJQk6bwIkFfltmBdvw9QJ31duVJdr1Vb/ZVLqk4OlP.lgiWPl3wJaXpesneRygSCWw7PqE/' developer; \
"

IMAGE_FEATURES += "ssh-server-openssh"

IMAGE_BOOT_FILES:append = " gpio-led-overlay.dtbo;overlays/gpio-led-overlay.dtbo"
IMAGE_BOOT_FILES:append = " gpio-button-overlay.dtbo;overlays/gpio-button-overlay.dtbo"
IMAGE_BOOT_FILES:append = " adxl345-overlay.dtbo;overlays/adxl345-overlay.dtbo"

do_image_wic[depends] += "gpio-led-overlay:do_deploy"
do_image_wic[depends] += "gpio-button-overlay:do_deploy"
do_image_wic[depends] += "adxl345-overlay:do_deploy"
