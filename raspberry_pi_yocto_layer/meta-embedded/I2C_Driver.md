**Enable I2C in yocto**

- Add this line in local.conf and built and boot the yocto image
  ``ENABLE_I2C = "1"``

- Check ``/sys/bus/i2c/devices``. There should be i2c device folder with name e.g. "i2c-1"

- Execute: ``cat /sys/bus/i2c/devices/i2c-1/name``

  Example output: ``bcm2835 (i2c@7e804000)``

- Execute the command ``ls /proc/device-tree/soc/`` and see if i2c device is present
-  E.g. ``cat /proc/device-tree/soc/i2c@7e804000/status`` should give _okay_


**Important Linux I2C structures**

There are three important concepts:

| Structure            | Responsibility                     |
| -------------------- | ---------------------------------- |
| `struct i2c_adapter` | Represents an I2C bus/controller   |
| `struct i2c_client`  | Represents one device on that bus  |
| `struct i2c_driver`  | Implements the driver for a device |

For your ADXL345, the i2c address is 0x53:

- The Raspberry Pi controller provides the adapter.
- Linux creates an I2C client for address `0x53`.
- Our driver registers an `i2c_driver` that matches the ADXL345 device.

**Kernel module code adxl345.c**

```

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#include <linux/of.h>
#include <linux/sysfs.h>

#define ADXL345_REG_DEVID       0x00
#define ADXL345_DEVID           0xE5

struct adxl345_data {
    struct i2c_client *client;
    u8 device_id;
};

/*
 * Read the ADXL345 device ID register.
 */
static int adxl345_read_device_id(struct i2c_client *client)
{
    int ret;

    ret = i2c_smbus_read_byte_data(client, ADXL345_REG_DEVID);

    if (ret < 0) {
        dev_err(&client->dev,
                "Failed to read device ID: %d\n", ret);
        return ret;
    }

    return ret;
}

/*
 * Sysfs attribute: device_id
 */
static ssize_t device_id_show(struct device *dev,
                              struct device_attribute *attr,
                              char *buf)
{
    struct adxl345_data *data = dev_get_drvdata(dev);

    return sysfs_emit(buf, "0x%02X\n", data->device_id);
}

static DEVICE_ATTR_RO(device_id);

static struct attribute *adxl345_attributes[] = {
    &dev_attr_device_id.attr,
    NULL,
};

static const struct attribute_group adxl345_attribute_group = {
    .attrs = adxl345_attributes,
};

/*
 * Called when the ADXL345 client is matched with this driver.
 */
static int adxl345_probe(struct i2c_client *client)
{
    struct adxl345_data *data;
    int ret;

    dev_info(&client->dev, "ADXL345 probe started\n");

    if (!i2c_check_functionality(client->adapter,
                                 I2C_FUNC_SMBUS_READ_BYTE_DATA)) {
        dev_err(&client->dev,
                "SMBus byte-data transactions not supported\n");
        return -EOPNOTSUPP;
    }

    data = devm_kzalloc(&client->dev, sizeof(*data), GFP_KERNEL);
    if (!data)
        return -ENOMEM;

    data->client = client;

    i2c_set_clientdata(client, data);

    ret = adxl345_read_device_id(client);
    if (ret < 0)
        return ret;

    data->device_id = ret;

    dev_info(&client->dev,
             "ADXL345 device ID: 0x%02X\n", data->device_id);

    if (data->device_id != ADXL345_DEVID) {
        dev_err(&client->dev, "Unexpected device ID\n");
        return -ENODEV;
    }

    ret = sysfs_create_group(&client->dev.kobj,
                             &adxl345_attribute_group);
    if (ret)
        return ret;

    dev_info(&client->dev, "ADXL345 successfully initialized\n");

    return 0;
}

/*
 * Called when the driver is removed.
 */
static void adxl345_remove(struct i2c_client *client)
{
    sysfs_remove_group(&client->dev.kobj,
                       &adxl345_attribute_group);

    dev_info(&client->dev, "ADXL345 removed\n");
}

static const struct of_device_id adxl345_of_match[] = {
    { .compatible = "adi,adxl345" },
    { }
};
MODULE_DEVICE_TABLE(of, adxl345_of_match);

static struct i2c_driver adxl345_driver = {
    .driver = {
        .name = "adxl345",
        .of_match_table = adxl345_of_match,
    },
    .probe = adxl345_probe,
    .remove = adxl345_remove,
};

module_i2c_driver(adxl345_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("Simple ADXL345 I2C accelerometer driver");


```

Lets understand the above code.

**The I2C driver registration**

```
static struct i2c_driver adxl345_driver = {
    .driver = {
        .name = "adxl345",
        .of_match_table = adxl345_of_match,
    },
    .probe = adxl345_probe,
    .remove = adxl345_remove,
};
```
This registers our driver with the Linux I2C subsystem.

**Device Tree matching**

```
static const struct of_device_id adxl345_of_match[] = {
    { .compatible = "adi,adxl345" },
    { }
};
```

Linux calls adxl345_probe() when it finds an I2C client whose Device Tree "compatible" property matches this entry

**Reading the sensor register**

``i2c_smbus_read_byte_data(client, 0x00);``

This is a Linux-provided helper that reads one byte from an 8-bit register address.

**Sysfs interface**

After successful initialization, we expose:

``/sys/bus/i2c/devices/1-0053/device_id``

Reading this file should return: 0xE5



**Create the Device Tree overlay**

```

/dts-v1/;
/plugin/;

/ {
    compatible = "brcm,bcm2837";

    fragment@0 {
        target = <&i2c1>;

        __overlay__ {
            status = "okay";

            #address-cells = <1>;
            #size-cells = <0>;

            adxl345@53 {
                compatible = "adi,adxl345";
                reg = <0x53>;
                status = "okay";
            };
        };
    };
};

```


Perfect. Now we'll connect the physical ADXL345 sensor to our custom kernel driver through the Device Tree.

Since you're using the Raspberry Pi 3 Model B and Yocto with `meta-raspberrypi`, I suggest creating a separate Device Tree overlay for the ADXL345. This keeps the sensor configuration independent of your existing GPIO overlay.

## **1. Create the Device Tree overlay**

In your `meta-embedded` layer, create:

```
meta-embedded/
└── recipes-kernel/
    └── adxl345-driver/
        ├── adxl345-driver_1.0.bb
        └── files/
            ├── adxl345.c
            ├── Makefile
            └── adxl345-overlay.dts
```

Create `adxl345-overlay.dts`:

```

/dts-v1/;
/plugin/;

/ {
    compatible = "brcm,bcm2837";

    fragment@0 {
        target = <&i2c1>;

        __overlay__ {
            status = "okay";

            #address-cells = <1>;
            #size-cells = <0>;

            adxl345@53 {
                compatible = "adi,adxl345";
                reg = <0x53>;
                status = "okay";
            };
        };
    };
};

```

**Understanding the important properties**

| Property           | Meaning                                  |
| ------------------ | ---------------------------------------- |
| `target = <&i2c1>` | Applies the overlay to Raspberry Pi I2C1 |
| `status = "okay"`  | Enables the I2C controller               |
| `adxl345@53`       | Node name containing the I2C address     |
| `compatible`       | Matches our driver's compatible string   |
| `reg = <0x53>`     | ADXL345 I2C address                      |

Notice that the `compatible` string is identical to the one in our driver:

```
{ .compatible = "adi,adxl345" }
```

This is essential for Device Tree matching.

**Build and boot**

- Create a similar receipe shown in ![GPIO_LED_Driver](https://github.com/ishansheth/Embedded-Linux-RPI/blob/main/raspberry_pi_yocto_layer/meta-embedded/GPIO_LED_Driver.md )
to build the driver module and device-tree-overlay

- Do the necessary changes so that .dtbo file appears in /boot/overlay folder in the image
- Add configuration entry in _build/local.conf_ so that _"dtoverlay=adxl345-overlay"_ appears in _/boot/config.txt_
- Verify that the ADXL345 node exists in the live Device Tree:
  - Check ``ls /proc/device-tree/soc/i2c@7e804000/`` and look for `adxl345@53`
  - Check `cat /proc/device-tree/soc/i2c@7e804000/adxl345@53/compatible`. Output should be `adi,adxl345`
  - Read our sysfs attribute: `cat /sys/bus/i2c/devices/1-0053/device_id`. Output should be `0xE5`

- This verifies the complete path:
  
  Device Tree → I2C subsystem → I2C client → Custom kernel driver → Sensor register read → Sysfs 







