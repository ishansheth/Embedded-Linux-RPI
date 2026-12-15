
**Architecture of GPIO Driver**

    **Device Tree overlay**
    
    `led-gpios = <&gpio 17 GPIO_ACTIVE_HIGH>;`
    
    **Platform device**
    
    Provides the GPIO mapping to the driver
    
    **GPIO kernel driver**
    
    `devm_gpiod_get()`
    
    **GPIO17**
    
    LED ON / OFF
    
    This is the modern Linux approach: the driver requests a GPIO by its function (`led`), rather than knowing its global GPIO number.


**Implement Device driver code**

- ``gpio_led_timer.c``

```
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/leds.h>
#include <linux/of.h>
#include <linux/err.h>

struct gpio_led_data {
    struct gpio_desc *led_gpio;
    struct led_classdev cdev;
};

/*
 * Called by the LED framework when userspace changes brightness.
 */
static int gpio_led_set_brightness(struct led_classdev *cdev,
                                   enum led_brightness brightness)
{
    struct gpio_led_data *data =
        container_of(cdev, struct gpio_led_data, cdev);

    gpiod_set_value_cansleep(data->led_gpio,
                             brightness ? 1 : 0);

    return 0;
}

static int gpio_led_probe(struct platform_device *pdev)
{
    struct gpio_led_data *data;
    int ret;

    dev_info(&pdev->dev, "GPIO LED driver probe started\n");

    data = devm_kzalloc(&pdev->dev, sizeof(*data), GFP_KERNEL);
    if (!data)
        return -ENOMEM;

    data->led_gpio = devm_gpiod_get(&pdev->dev,
                                    "led",
                                    GPIOD_OUT_LOW);

    if (IS_ERR(data->led_gpio))
        return dev_err_probe(&pdev->dev,
                             PTR_ERR(data->led_gpio),
                             "Failed to get LED GPIO\n");

    data->cdev.name = "gpio-led";
    data->cdev.max_brightness = 1;
    data->cdev.brightness_set_blocking =
        gpio_led_set_brightness;

    ret = devm_led_classdev_register(&pdev->dev, &data->cdev);
    if (ret)
        return dev_err_probe(&pdev->dev, ret,
                             "Failed to register LED class device\n");

    platform_set_drvdata(pdev, data);

    dev_info(&pdev->dev, "GPIO LED registered successfully\n");

    return 0;
}

static void gpio_led_remove(struct platform_device *pdev)
{
    dev_info(&pdev->dev, "GPIO LED driver removed\n");
}

static const struct of_device_id gpio_led_of_match[] = {
    { .compatible = "example,gpio-led" },
    { }
};

MODULE_DEVICE_TABLE(of, gpio_led_of_match);

static struct platform_driver gpio_led_driver = {
    .probe = gpio_led_probe,
    .remove = gpio_led_remove,
    .driver = {
        .name = "gpio-led",
        .of_match_table = gpio_led_of_match,
    },
};

module_platform_driver(gpio_led_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("Raspberry Pi GPIO LED platform driver");


```

This is the key line:
``  data->led_gpio = devm_gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW); ``

Let's break it down:
- ``devm_gpiod_get()`` requests a GPIO descriptor associated with the platform device.
- "led" tells Linux to look for the Device Tree property led-gpios.
- GPIOD_OUT_LOW configures the GPIO as an output, initially LOW.
- devm_ means the GPIO resource is automatically released when the device is detached or the driver is removed.

The driver doesn't know that the GPIO is number 17. That mapping comes entirely from Device Tree.

``struct led_classdev cdev;``
This represents our LED to the Linux LED subsystem.

``static int gpio_led_set_brightness(...)``
The LED framework calls this function whenever userspace changes the brightness.


``gpiod_set_value_cansleep(data->led_gpio,brightness ? 1 : 0);``
                         
We use gpiod_set_value_cansleep() because GPIO controllers can require operations that may sleep.

``devm_led_classdev_register(&pdev->dev, &data->cdev);``
This registers our LED with the kernel LED subsystem. The kernel creates the userspace interface automatically.


**Create the Device Tree overlay**

- ``gpio-led-overlay.dts``

```

/dts-v1/;
/plugin/;


/ {
	  compatible = "brcm,bcm2835";

    fragment@0 {
        target-path = "/";

        __overlay__ {
            gpio_led: gpio-led {
                compatible = "example,gpio-led";
                led-gpios = <&gpio 17 0>;
                status = "okay";
            };
        };
    };
};

```

How these two files connect:
Device Tree	Driver
compatible = "example,gpio-led"	Matches gpio_led_of_match
led-gpios	Requested using "led"
17	GPIO17 offset
0 -> Logical ON means physical HIGH

**Create the Makefile**

- meta-embedded/recipes-kernel/gpio-led/files/Makefile

```
obj-m += gpio_led_timer.o

all:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules

modules_install:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules_install

clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) clean

```

**Create the Yocto recipe**

- meta-embedded/recipes-kernel/gpio-led/gpio-led_1.0.bb

```

SUMMARY = "GPIO LED platform driver for Raspberry Pi"
DESCRIPTION = "Learning GPIO descriptor API with a platform driver"

LICENSE = "CLOSED"

inherit module

SRC_URI = " \
    file://gpio_led.c \
    file://Makefile \
"

S = "${UNPACKDIR}"

RPROVIDES:${PN} += "kernel-module-gpio-led"

```

**Create a dedicated overlay recipe**

-  recipes-kernel/gpio-led-overlay/gpio-led-overlay_1.0.bb

```

SUMMARY = "Custom GPIO LED Device Tree overlay"
DESCRIPTION = "Device Tree overlay for GPIO17 LED platform device"

LICENSE = "CLOSED"

DEPENDS += "dtc-native"

SRC_URI = "file://gpio-led-overlay.dts"

S = "${WORKDIR}"

inherit deploy

do_compile() {
    dtc -@ -I dts -O dtb \
        -o gpio-led-overlay.dtbo \
        ${WORKDIR}/gpio-led-overlay.dts
}

do_deploy() {
    install -d ${DEPLOYDIR}
    install -m 0644 ${S}/gpio-led-overlay.dtbo \
        ${DEPLOYDIR}/gpio-led-overlay.dtbo
}

addtask deploy after do_compile

```

What does this recipe do?
- dtc-native: provides the Device Tree compiler on your Ubuntu build machine.
- do_compile(): converts the .dts source into a .dtbo overlay.
- inherit deploy: provides the deployment mechanism.
- do_deploy(): places the compiled overlay into Yocto's deployment directory.


- Build the overlay: ```bitbake gpio-led-overlay```

**Add the overlay to your image recipe**

meta-embedded/recipes-core/images/embedded-linux-image.bb

```
IMAGE_BOOT_FILES:append = " gpio-led-overlay.dtbo;overlays/gpio-led-overlay.dtbo"

do_image_wic[depends] += "gpio-led-overlay:do_deploy"
```

The first line means:
- Source: gpio-led-overlay.dtbo in the deploy directory.
- Destination: overlays/gpio-led-overlay.dtbo in the boot partition.

This recipe will add the _gpio-led-overlay.dtbo_ in _/boot/overlay_ folder in the yocto image

**Load overlay during boot**

To automatically load the overlay during the boot time, we have to add the entry/line in _config.txt_ in _/boot_ folder in rpi.
_dtoverlay=gpio-led-overlay_

For this open conf/local.conf and add at the end 

``` RPI_EXTRA_CONFIG += "\n dtoverlay=gpio-led-overlay ```

Generally, during the boot time, out-of-tree modules are not loaded automatically. So you have to execute `modprobe`. But here in the driver source code, there is `MODULE_DEVICE_TABLE(of, gpio_led_of_match)`. 
When the kernel creates the platform device from the overlay's node, it emits a uevent with that modalias, and udev runs modprobe for it. So `probe` function gets executed and kernel loads `gpio-led` during boot time.

**Build yocto image**

``bitbake embedded-linux-image``

**Test**

- Check the LED interface: ``ls -l /sys/class/leds/``. You should see an entry named: ``gpio-led``

ON: ``sudo sh -c "echo 1 > /sys/class/leds/gpio-led/brightness" ``

OFF: ``sudo sh -c "echo 0 > /sys/class/leds/gpio-led/brightness" ``

- Its also possible to blink LED using timer as trigger

``sudo sh -c "echo timer >  /sys/class/leds/gpio-led/trigger"``

This will blink LED 500ms ON and 500ms OFF

- To stop the blinking

``sudo sh -c "echo none >  /sys/class/leds/gpio-led/trigger"``


