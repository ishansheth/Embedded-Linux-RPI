**1. What is the IIO subsystem?**

IIO is the standard Linux kernel subsystem for devices that measure physical quantities, such as:
- Accelerometers
- Gyroscopes
- Magnetometers
- Pressure sensors
- Temperature sensors
- ADCs and DACs
Our ADXL345 is an accelerometer, so IIO is a natural fit.

The important difference is that we don't need to create our own character device, define IOCTL commands, or implement custom userspace interfaces. The IIO core provides standard interfaces.

We'll start with the basic IIO device registration. Before implementing sensor channels or reading acceleration, we need to understand how the Linux IIO core manages a sensor device.

**Understand struct `iio_dev`**

The IIO subsystem uses struct iio_dev to represent an IIO device.

Unlike our character driver, where we manually allocated a device number, initialized a cdev, created a class and registered a device, the IIO core handles much of that infrastructure.

The main functions are:

```
devm_iio_device_alloc()
devm_iio_device_register()
```

- `devm_iio_device_alloc()` allocates an IIO device and associates it with the parent device.
- `devm_iio_device_register()` registers it with the IIO subsystem.
- The `devm_` prefix means resources are automatically released when the associated device is detached.

**Source code for ADXL345 with IIO**

`adxl345_iio.c`

```
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/iio/iio.h>
#include <linux/iio/sysfs.h>
#include <linux/err.h>

struct adxl345_data
{
	struct i2c_client* client;
};

#define ADXL345_CHANNEL(axis, index) \
{\
	.type = IIO_ACCEL, \
	.modified = 1, \
	.channel2 = IIO_MOD_##axis, \
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW), \
	.scan_index = index, \
	.scan_type = { \
		.sign = 's',\
		.realbits = 16, \
		.storagebits = 16, \
		.endianness = IIO_LE, \
	}, \
}

static const struct iio_chan_spec adxl345_channels[] = {
	ADXL345_CHANNEL(X,0),
	ADXL345_CHANNEL(Y,1),
	ADXL345_CHANNEL(Z,2),
};



static int adxl345_read_raw(struct iio_dev *indio_dev,
                            struct iio_chan_spec const *chan,
                            int *val,
                            int *val2,
                            long mask)
{
    switch (mask) {
    case IIO_CHAN_INFO_RAW:
        *val = 0;
        return IIO_VAL_INT;
    default:
        return -EINVAL;
    }
}

static const struct iio_info adxl345_iio_info = {
    .read_raw = adxl345_read_raw,
};

static int adxl345_iio_probe(struct i2c_client* client)
{
	struct iio_dev* indio_dev;
	struct adxl345_data* data;
	int ret;

	dev_info(&client->dev, "ADXL345 Probe started\n");

	indio_dev = devm_iio_device_alloc(&client->dev, sizeof(*data));
	if(!indio_dev)
	{
		return -ENOMEM;
	}

	data = iio_priv(indio_dev);
	data->client = client;

	indio_dev->name = "adxl345";
	indio_dev->modes = INDIO_DIRECT_MODE;
	indio_dev->channels = adxl345_channels;
	indio_dev->num_channels = ARRAY_SIZE(adxl345_channels);
	indio_dev->info = &adxl345_iio_info;


	ret = devm_iio_device_register(&client->dev, indio_dev);
	if(ret)
	{
		dev_err(&client->dev, "Failed to register ADXL345 IIO device: ret = %d, channels = %d, modes = %d \n", ret, indio_dev->num_channels, indio_dev->modes);
		return ret;
	}

	dev_info(&client->dev, "ADXL345 IIO device registered\n");
	return 0;
}

static const struct of_device_id adxl345_of_match[] = {
	{.compatible = "adi,adxl345"},
	{}
};

MODULE_DEVICE_TABLE(of, adxl345_of_match);

static struct i2c_driver adxl345_iio_driver = {
	.driver = {
		.name = "adxl345_iio",
		.of_match_table = adxl345_of_match,
	},
	.probe = adxl345_iio_probe,
};

module_i2c_driver(adxl345_iio_driver);

MODULE_LICENSE("GPL");

```
**Verify**

- Check `ls -l /sys/bus/iio/devices/` there should be a one device registered "iio:device0"
- Check `ls -l /sys/bus/iio/devices/iio:device0/`, output should be:
  	```
	dev
	name
	in_accel_x_raw
	in_accel_y_raw
	in_accel_z_raw

    ```
- Understand the naming convention: in_accel_x_raw

  	-in:	Input measurement
  
  	-accel:	Accelerometer
  
	-x:	X-axis
  
	-raw: Raw sensor value
  
- `read_raw()` callback currently returns zero, so reading these files `in_accel_x_raw,in_accel_y_raw,in_accel_z_raw` should return 0.


**Implement read_raw() with correct values**

- Implement the function to read data from sensor
  
```
static int adxl345_read_acceleration(struct adxl345_data *data,
                                     int axis,
                                     int *val)
{
    u8 buf[ADXL345_DATA_LENGTH];
    s16 accel[3];
    int ret;

    ret = i2c_smbus_read_i2c_block_data(
                data->client,
                ADXL345_REG_DATAX0,
                ADXL345_DATA_LENGTH,
                buf);

    if (ret < 0)
        return ret;

    if (ret != ADXL345_DATA_LENGTH)
        return -EIO;

    accel[0] = (s16)((buf[1] << 8) | buf[0]);
    accel[1] = (s16)((buf[3] << 8) | buf[2]);
    accel[2] = (s16)((buf[5] << 8) | buf[4]);

    *val = accel[axis];

    return 0;
}
```

- Implement read_raw() callback with filling the correct values

```

static int adxl345_read_raw(struct iio_dev *indio_dev,
                            struct iio_chan_spec const *chan,
                            int *val,
                            int *val2,
                            long mask)
{
    struct adxl345_data *data = iio_priv(indio_dev);
    int ret;

    switch (mask) {
    case IIO_CHAN_INFO_RAW:

        ret = adxl345_read_acceleration(data,
                                        chan->scan_index,
                                        val);

        if (ret < 0)
            return ret;

        return IIO_VAL_INT;

    default:
        return -EINVAL;
    }
}
```

**Sample user application to read ADXL345 values**

```

#include <stdio.h>
#include <stdlib.h>

#define IIO_PATH "/sys/bus/iio/devices/iio:device0"

static int read_sensor_value(const char *attribute)
{
    char path[256];
    FILE *fp;
    int value;

    snprintf(path, sizeof(path), "%s/%s", IIO_PATH, attribute);

    fp = fopen(path, "r");
    if (fp == NULL) {
        perror("Failed to open IIO attribute");
        return -1;
    }

    if (fscanf(fp, "%d", &value) != 1) {
        fprintf(stderr, "Failed to read sensor value\n");
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return value;
}

int main(void)
{
    int x, y, z;

    while (1) {
        x = read_sensor_value("in_accel_x_raw");
        y = read_sensor_value("in_accel_y_raw");
        z = read_sensor_value("in_accel_z_raw");

        if (x < 0 || y < 0 || z < 0) {
            /* Note: negative sensor readings are valid.
               A production application should use a separate
               status return to distinguish errors. */
            break;
        }

        printf("X: %d, Y: %d, Z: %d\n", x, y, z);
        usleep(500000);
    }

    return EXIT_SUCCESS;
}

```
