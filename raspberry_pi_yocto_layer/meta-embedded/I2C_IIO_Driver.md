**What is the IIO subsystem?**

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

**IIO Buffered Data acquisition**

Until now, our application reads X, Y and Z individually through sysfs. This is called direct-mode access. For continuous sensor measurements, IIO provides a much more efficient mechanism: **buffered capture**.

For example, instead of making three separate sysfs reads for every measurement, the application can read a stream of samples containing X, Y and Z.

**Important distinction: direct mode vs buffered mode**

| Direct mode               | Buffered mode                  |
| ------------------------- | ------------------------------ |
| Individual measurements   | Continuous sample collection   |
| Sysfs attributes          | IIO character device           |
| `read_raw()`              | Buffer infrastructure          |
| Good for occasional reads | Good for high-rate acquisition |

One important detail: our current driver only implements direct-mode reads. Registering an IIO device does not automatically provide buffered capture.

For buffered capture, we need to configure IIO channels for scanning and connect them to a buffer.

ADXL345 hardware data-ready interrupt. The A_INT1 pin on your GY-80 board is the ADXL345's interrupt output 1. We can connect it to a Raspberry Pi GPIO and use it to trigger IIO buffered acquisition.

**Driver Architecture**

> ADXL345 accelerometer. Measures X, Y and Z acceleration. DATA_READY interrupt via A_INT1

										🔽

> Raspberry Pi GPIO IRQ. Interrupt handler detects data ready. IIO trigger poll

										🔽

> IIO triggered-buffer handler. Reads X, Y, Z over I2C

										🔽

> IIO buffer → /dev/iio:device0

										🔽

> Userspace reads timestamped samples

This is an important distinction: the hardware interrupt does not directly read the sensor. It notifies the driver that new data is ready. The IIO threaded handler then performs the I2C transaction in process context.

**Hardware connection**

I suggest using **GPIO22 (physical pin 15)** on the Raspberry Pi.

Connect:

| GY-80  | Raspberry Pi 3           |
| ------ | ------------------------ |
| A_INT1 | GPIO22 (physical pin 15) |
| GND    | GND (physical pin 14)    |

Keep the sensor and Raspberry Pi grounds common. Make sure A_INT1 outputs 3.3 V, not 5 V, before connecting it to the GPIO.

**Configure the ADXL345 data-ready interrupt**

The ADXL345 has three relevant registers:

| Register   | Address | Purpose                          |
| ---------- | ------- | -------------------------------- |
| INT_ENABLE | `0x2E`  | Enable selected interrupts       |
| INT_MAP    | `0x2F`  | Route interrupts to INT1 or INT2 |
| INT_SOURCE | `0x30`  | Identify the interrupt source    |

The data-ready interrupt is bit 7 (`0x80`).

Our intended configuration is:

- Enable DATA_READY in `INT_ENABLE`.
- Route DATA_READY to INT1 using `INT_MAP`.
- Keep the default active-high interrupt polarity.
- Connect INT1 to GPIO22.

When new acceleration data is available, the ADXL345 will assert A_INT1.

**Linux driver architecture**

We'll implement a proper IIO hardware trigger.

There will be three important operations:

1. Configure the ADXL345 interrupt.
2. Handle the Raspberry Pi GPIO interrupt and call `iio_trigger_poll()`.
3. Let the IIO threaded handler read the acceleration data and push it into the buffer.

We can also disable the sensor interrupt when the IIO buffer is disabled.

We’ll add GPIO22 as the interrupt line in the overlay, then update the driver to request the GPIO IRQ and connect it to the IIO trigger mechanism.

**Update the Device Tree overlay**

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

                interrupt-parent = <&gpio>;
                interrupts = <22 2>;
            };
        };
    };
};

```

The interrupt flags are:
- 22: GPIO number.
- 2: Falling-edge trigger (IRQ_TYPE_EDGE_FALLING).

Why falling edge?
The ADXL345's DATA_READY interrupt is active-high by default, so we can initially use a falling edge to detect the end of the pulse. We will verify the interrupt behavior when testing the hardware.


**Request the IRQ in your driver**

Add this to your `probe()` function after obtaining `client->irq`:

```
if (client->irq <= 0) {
    dev_err(&client->dev, "Invalid IRQ\n");
    return -EINVAL;
}

ret = devm_request_threaded_irq(&client->dev,
                                client->irq,
                                NULL,
                                adxl345_irq_handler,
                                IRQF_TRIGGER_RISING | IRQF_ONESHOT,
                                "adxl345",
                                indio_dev);

if (ret) {
    dev_err(&client->dev, "Failed to request IRQ: %d\n", ret);
    return ret;
}
```

For now, create a simple threaded handler:

```
static irqreturn_t adxl345_irq_handler(int irq, void *private)
{
    struct iio_dev *indio_dev = private;

    dev_info(&indio_dev->dev, "ADXL345 interrupt received\n");

    return IRQ_HANDLED;
}
```

After this, build the yocto image `embedded-linux-image` and boot:

Check: `cat /proc/interrupts`, there should be a new interrupt entry related to pin 22. e.g. `186:  0  0  0  0  pinctrl-bcm2835  22 Edge  adxl345`

Here 186 is the client IRQ value.

Once you see the interrupt entry, it completes the interrupt chain:

ADXL345 A_INT1 → GPIO22 → Linux IRQ 186 → our interrupt handler.

Next, we'll configure the ADXL345 to generate an interrupt whenever new acceleration data is available (DATA_READY).

**Configure DATA_READY in your driver**

For DATA_READY:
- Bit 7 (0x80) in INT_ENABLE enables the interrupt.
- Bit 7 (0x80) in INT_MAP selects INT2 when set. Clearing it routes DATA_READY to INT1.
- Bit 7 (0x80) in INT_SOURCE indicates DATA_READY.

Add below constants in the driver:

```
#define ADXL345_REG_INT_ENABLE    0x2E
#define ADXL345_REG_INT_MAP       0x2F
#define ADXL345_REG_INT_SOURCE    0x30

#define ADXL345_INT_DATA_READY    BIT(7)
```

Add the following configuration to your probe() function, after the device ID check and measurement-mode configuration:

```
/* Route DATA_READY to INT1 */
ret = i2c_smbus_write_byte_data(client,
                                ADXL345_REG_INT_MAP,
                                0x00);
if (ret < 0)
    return ret;

/* Enable DATA_READY interrupt */
ret = i2c_smbus_write_byte_data(client,
                                ADXL345_REG_INT_ENABLE,
                                ADXL345_INT_DATA_READY);
if (ret < 0)
    return ret;
	
```

With this, you should be abel to see the interrupt handler getting executed, but only once. 

When the data is ready, ADXL345 generates interrupt. But it will not generate next interrupt until the data is read. In the interrupt handler, we have to read X,Y,Z values to clear the interrupt and then next interrupt will be triggered when data is ready again.

```
static irqreturn_t adxl345_irq_handler(int irq, void *private)
{
    struct iio_dev *indio_dev = private;
    struct adxl345_data *data = iio_priv(indio_dev);

    u8 buf[6];
    int ret;

    /* Read INT_SOURCE for diagnostics */
    ret = i2c_smbus_read_byte_data(data->client,
                                   ADXL345_REG_INT_SOURCE);

    if (ret < 0)
        return IRQ_HANDLED;

    dev_info(&indio_dev->dev,
             "INT_SOURCE = 0x%02x\n", ret);

    /* Read all acceleration registers to clear DATA_READY */
    ret = i2c_smbus_read_i2c_block_data(data->client,
                                        ADXL345_REG_DATAX0,
                                        6,
                                        buf);

    if (ret < 0) {
        dev_err(&indio_dev->dev,
                "Failed to read acceleration data: %d\n", ret);
    }

    return IRQ_HANDLED;
}
```

**Integrate with the IIO trigger**

Currently, our interrupt handler reads the sensor data itself. We want to move towards the standard IIO architecture.

The intended flow will be:
1. Hardware interrupt arrives on GPIO22.
2. Linux invokes our IRQ handler.
3. The IRQ handler notifies the IIO trigger using iio_trigger_poll().
4. The IIO triggered-buffer handler runs in thread context.
5. It reads X, Y and Z over I2C.
6. It pushes the sample into the IIO buffer with a timestamp.
7. Userspace reads samples from /dev/iio:device0.


An important design improvement: The diagnostic handler currently reads the acceleration registers to clear DATA_READY. In the final design, that read should happen in the IIO triggered-buffer handler, not in the diagnostic IRQ handler.


The main APIs are:

`devm_iio_trigger_alloc()` ->	Allocate our hardware-backed IIO trigger

`devm_iio_trigger_register()` ->	Register it with the IIO subsystem

`iio_trigger_poll()` ->	Notify IIO that a hardware event occurred

`devm_iio_triggered_buffer_setup()`	-> Connect the trigger to the buffered acquisition handler


We'll also implement a trigger callback called `set_trigger_state()`.

- When userspace enables the IIO buffer, it enables the ADXL345 DATA_READY interrupt.
- When userspace disables the buffer, it disables that interrupt.

**Extend struct adxl345_data**

Modify your structure:

```
struct adxl345_data
{
    struct i2c_client *client;
    struct iio_trigger *trig;
};

```

**Simplify the hardware IRQ handler**

```
static irqreturn_t adxl345_irq_handler(int irq, void *private)
{
    struct iio_dev *indio_dev = private;
    struct adxl345_data *data = iio_priv(indio_dev);

    iio_trigger_poll(data->trig);

    return IRQ_HANDLED;
}
```

What happens here?
- The ADXL345 generates DATA_READY.
- GPIO22 generates a rising-edge interrupt.
- Linux invokes adxl345_irq_handler().
- iio_trigger_poll() informs the IIO subsystem that a new sample is available.
- IIO schedules the triggered-buffer handler to perform the I2C transaction.

Notice that there is no I2C communication in this hardware IRQ handler.

**Add trigger callback**

```
static int adxl345_set_trigger_state(struct iio_trigger *trig,
                                     bool state)
{
    /* Enable or disable ADXL345 DATA_READY interrupt */
	 struct iio_dev *indio_dev = iio_trigger_get_drvdata(trig);
    struct adxl345_data *data = iio_priv(indio_dev);
    int ret;

    if (state) {
        /* Enable DATA_READY interrupt */
        ret = i2c_smbus_write_byte_data(data->client,
                                        ADXL345_REG_INT_ENABLE,
                                        ADXL345_INT_DATA_READY);
    } else {
        /* Disable DATA_READY interrupt */
        ret = i2c_smbus_write_byte_data(data->client,
                                        ADXL345_REG_INT_ENABLE,
                                        0x00);
    }

    if (ret < 0)
        return ret;

    return 0;
}
```

This callback will control the INT_ENABLE register:

|IIO buffer state  |	ADXL345 INT_ENABLE		 |
|------------------|-----------------------------|
|Buffer enabled	   |   DATA_READY enabled (0x80) |
|Buffer disabled   |   DATA_READY disabled (0x00)|


**Define trigger operations**

```
static const struct iio_trigger_ops adxl345_trigger_ops = {
    .set_trigger_state = adxl345_set_trigger_state,
};
```

**Allocate and register the trigger**

Add this code in your probe() function after initializing indio_dev->info, channels, and num_channels, but before registering the IIO device.

```
data->trig = devm_iio_trigger_alloc(&client->dev,
                                    "%s-dev%d",
                                    indio_dev->name,
                                    iio_device_id(indio_dev));

if (!data->trig)
    return -ENOMEM;

data->trig->ops = &adxl345_trigger_ops;

iio_trigger_set_drvdata(data->trig, indio_dev);

ret = devm_iio_trigger_register(&client->dev, data->trig);
if (ret) {
    dev_err(&client->dev, "Failed to register IIO trigger: %d\n", ret);
    return ret;
}
```

Currently DATA_READY is enbaled in `probe()` function immediately. We will remove this and disable it.

The IIO subsystem will enable it later through `adxl345_set_trigger_state()`.

Add this:

```
ret = i2c_smbus_write_byte_data(client,
                                ADXL345_REG_INT_ENABLE,
                                0x00);
if (ret < 0)
    return ret;
	
```

Also, register the hardware IRQ after allocating/registering the trigger. Otherwise, an interrupt could arrive before `data->trig` is initialized.

**Implement the triggered-buffer handler**

This handler will:
1. Read the six acceleration bytes over I2C.
2. Convert them into three signed 16-bit values.
3. Add a timestamp.
4. Push the complete sample into the IIO buffer.

Add the necessary header.

```
#include <linux/iio/buffer.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/unaligned.h>
```

Then implement triggered buffer handler:

```
static irqreturn_t adxl345_trigger_handler(int irq, void *private)
{
    struct iio_poll_func *pf = private;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct adxl345_data *data = iio_priv(indio_dev);

	u8 scan[16] __aligned(8) = {0};
    u8 buf[6];
    int ret;

    ret = i2c_smbus_read_i2c_block_data(data->client,
                                        ADXL345_REG_DATAX0,
                                        6,
                                        buf);
    if (ret != 6) {
        dev_err(&data->client->dev,
                "Failed to read acceleration data: %d\n", ret);
        goto done;
    }

	put_unaligned_le16((s16)get_unaligned_le16(&buf[0]), &scan[0]);
	put_unaligned_le16((s16)get_unaligned_le16(&buf[2]), &scan[2]);
	put_unaligned_le16((s16)get_unaligned_le16(&buf[4]), &scan[4]);
	
	iio_push_to_buffers_with_timestamp(indio_dev,
	                                   scan,
	                                   pf->timestamp);
									   
done:
    iio_trigger_notify_done(indio_dev->trig);
    return IRQ_HANDLED;
}
```

In your `probe()`, before `devm_iio_device_register()`, add:

```
indio_dev->modes = INDIO_DIRECT_MODE | INDIO_BUFFER_SOFTWARE;

ret = devm_iio_triggered_buffer_setup(&client->dev,
                                      indio_dev,
                                      NULL,
                                      adxl345_trigger_handler,
                                      NULL);
if (ret) {
    dev_err(&client->dev,
            "Failed to setup triggered buffer: %d\n", ret);
    return ret;
}
```

Keep your existing X/Y/Z channels and soft timestamp channel:

```
static const struct iio_chan_spec adxl345_channels[] = {
    ADXL345_CHANNEL(X, 0),
    ADXL345_CHANNEL(Y, 1),
    ADXL345_CHANNEL(Z, 2),
    IIO_CHAN_SOFT_TIMESTAMP(3),
};
```

**Verify**

- Check: `/sys/bus/iio/devices/`

	There should be two folders:
	
	```
	iio:device0
	trigger0
	```

- Check trigger name: `cat /sys/bus/iio/devices/trigger0/name`

	Ìt should be: `adxl345-dev0`


**Configure trigger**

- Select trigger for `iio:device0`: `echo adxl345-dev0 > /sys/bus/iio/devices/iio:device0/trigger/current_trigger`
- verify: `cat /sys/bus/iio/devices/iio:device0/trigger/current_trigger`
- Configure the IIO scan channels: `ls /sys/bus/iio/devices/iio:device0/scan_elements/`
  	there should be
  	```
		in_accel_x_en
		in_accel_y_en
		in_accel_z_en
		in_timestamp_en
	```

- Enable all three acceleration axes and the timestamp:
  ```
	cd /sys/bus/iio/devices/iio:device0/scan_elements
	
	echo 1 > in_accel_x_en
	echo 1 > in_accel_y_en
	echo 1 > in_accel_z_en
	echo 1 > in_timestamp_en
  ```
- Set buffer length: `echo 128 > /sys/bus/iio/devices/iio:device0/buffer/length`
- Enable the buffer: `echo 1 > /sys/bus/iio/devices/iio:device0/buffer/enable`
- Check `dmesg`

**Create the userspace application**

create `adxl345_reader.c`

```

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <inttypes.h>

#define IIO_DEVICE "/dev/iio:device0"

/*
 * Expected scan layout:
 *
 * X         : 16 bits
 * Y         : 16 bits
 * Z         : 16 bits
 * Padding   : 16 bits
 * Timestamp : 64 bits
 *
 * Total     : 16 bytes
 */
struct adxl345_scan {
    int16_t x;
    int16_t y;
    int16_t z;
    uint16_t padding;
    int64_t timestamp;
};

int main(void)
{
    int fd;
    struct adxl345_scan scan;
    ssize_t bytes_read;

    fd = open(IIO_DEVICE, O_RDONLY);

    if (fd < 0) {
        perror("Failed to open IIO device");
        return EXIT_FAILURE;
    }

    printf("Reading ADXL345 samples...\n");

    while (1) {
        bytes_read = read(fd, &scan, sizeof(scan));

        if (bytes_read < 0) {
            if (errno == EINTR)
                continue;

            perror("IIO read failed");
            break;
        }

        if (bytes_read == 0)
            break;

        if (bytes_read != sizeof(scan)) {
            fprintf(stderr, "Unexpected scan size: %zd\n",
                    bytes_read);
            break;
        }

        printf("X: %6d  Y: %6d  Z: %6d  Timestamp: %" PRId64 "\n",
               scan.x,
               scan.y,
               scan.z,
               scan.timestamp);
    }

    close(fd);
    return EXIT_SUCCESS;
}

```

**Important**

The IIO scan elements layout contains 16 bytes:

- X: 16 bits (2 bytes)
- Y: 16 bits (2 bytes)
- Z: 16 bits (2 bytes)
- Alignment padding: 2 bytes 
- Timestamp: 64 bits (8 bytes)

The important lesson is that the buffer layout must match the enabled IIO scan elements, including alignment and timestamp storage.

So the scan buffer needs 16 bytes for this layout, not just the 6 bytes used for the three acceleration X,Y,Z values.

Therefore we have `u8 scan[16] __aligned(8) = {0};` in the `adxl345_trigger_handler`function.


**What if you keep the same struct layout but disable `in_accel_x_en` ?**

If you disable in_accel_x_en, the X-axis data is not included in the scan buffer at all.

The kernel packs only the enabled scan elements. It does not reserve 2 bytes for disabled channels.

For configuration:

```
in_accel_x_en = 1
in_accel_y_en = 1
in_accel_z_en = 1
in_timestamp_en = 1
```

The buffer layout is:

|Offset	| Data       |
|-------|------------|
|0–1	|	X        |
|2–3	|	Y        |
|4–5	|	Z        |
|6–7	|	Padding  |
|8–15	|   Timestamp|

If you disable x channel:

```
in_accel_x_en = 0
in_accel_y_en = 1
in_accel_z_en = 1
in_timestamp_en = 1
```

layout becomes

|Offset	|  Data       |
|-------|-------------|
|0–1	|	Y         |
|2–3	|	Z         |
|4–7	|	Padding   |
|8–15	|   Timestamp |


If you disable X but continue using this structure, your application will incorrectly interpret:
- Y as X
- Z as Y
- Padding or timestamp data as Z
The application might still print numbers, but they will be incorrect.
