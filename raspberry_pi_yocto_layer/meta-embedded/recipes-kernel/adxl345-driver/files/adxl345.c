#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#include <linux/of.h>
#include <linux/sysfs.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>

#include "adxl345_ioctl.h"

#define ADXL345_REG_DEVID 0x00
#define ADXL345_DEVID 0xE5

#define ADXL345_REG_DATAX0 0x32
#define ADXL345_DATA_LENGTH 6

#define ADXL345_REG_POWER_CTL 0x2D
#define ADXL345_MEASURE BIT(3)

#define ADXL345_REG_DATA_FORMAT 0x31
#define ADXL345_RANGE_2G 0x00
#define ADXL345_RANGE_4G 0x01
#define ADXL345_RANGE_8G 0x02
#define ADXL345_RANGE16G 0x03

#define ADXL345_RANGE_MASK 0x03

struct adxl345_data
{
	struct i2c_client* client;
	u8 device_id;
	u8 range;

	dev_t devt;
	struct cdev char_dev;
	struct class* dev_class;
	struct device* char_device;
	struct mutex lock;
};

struct adxl345_accel
{
	s16 x;
	s16 y;
	s16 z;
};


static int adxl345_read_device_id(struct i2c_client* client)
{
	int ret;

	ret = i2c_smbus_read_byte_data(client, ADXL345_REG_DEVID);
	if(ret < 0)
	{
		dev_err(&client->dev, "Failed to read device ID: %d\n", ret);
		return ret;
	}

	return ret;
}

static int adxl345_set_range(struct adxl345_data* data, u8 range)
{

	int ret;
	int regval = i2c_smbus_read_byte_data(data->client, ADXL345_REG_DATA_FORMAT);
	if(regval < 0)
	{
		return regval;
	}

	regval &= ~ADXL345_RANGE_MASK;
	regval |= range;

	ret = i2c_smbus_write_byte_data(data->client, ADXL345_REG_DATA_FORMAT, regval);
	if(ret < 0)
	{
		return ret;
	}

	data->range = range;
	return 0;
}

static long adxl345_ioctl(struct file* f, unsigned int cmd, unsigned long arg)
{
	struct adxl345_data* data = f->private_data;
	__u8 device_id;
	uint8_t range;

	switch(cmd)
	{
		case ADXL345_IOC_GET_DEVICE_ID:
			if(mutex_lock_interruptible(&data->lock))
			{
				return -ERESTARTSYS;
			}
			device_id = data->device_id;
			mutex_unlock(&data->lock);

			if(copy_to_user((__u8 __user*)arg, &device_id, sizeof(device_id)))
			{
				return -EFAULT;
			}
			break;
		case ADXL345_IOC_SET_RANGE:
			if(copy_from_user(&range, (__u8 __user*)arg, sizeof(range)))
			{
				return -EFAULT;
			}

			if(mutex_lock_interruptible(&data->lock))
			{
				return -ERESTARTSYS;
			}
			int ret = adxl345_set_range(data,range);
			mutex_unlock(&data->lock);
			if(ret < 0)
			{
				return ret;
			}
			dev_info(data->char_device, "Setting the range: 0x%02x \n",range);
			break;

		case ADXL345_IOC_GET_RANGE:
			if(mutex_lock_interruptible(&data->lock))
			{
				return -ERESTARTSYS;
			}

			range = data->range;
			mutex_unlock(&data->lock);

			if(copy_to_user((__u8 __user*)arg, &range, sizeof(range)))
			{
				return -EFAULT;
			}
			dev_info(data->char_device, "Getting the range: 0x%02x \n",range);
			break;
		default:
			return -ENOTTY;

	}
	return 0;
}


static int adxl345_read_acceleration(struct i2c_client* client, s16* x, s16* y, s16* z)
{
	u8 data[ADXL345_DATA_LENGTH];
	int ret;

	ret = i2c_smbus_read_i2c_block_data(client, ADXL345_REG_DATAX0, ADXL345_DATA_LENGTH, data);

	if(ret < 0)
	{
		return ret;
	}

	if(ret != ADXL345_DATA_LENGTH)
	{
		return -EIO;
	}

	*x = (s16)(data[1]<<8|data[0]);
	*y = (s16)(data[3]<<8|data[2]);
	*z = (s16)(data[5]<<8|data[4]);

	return 0;
}

static int adxl345_open(struct inode* node, struct file* f)
{
	struct adxl345_data* data;
	data = container_of(node->i_cdev,struct adxl345_data,char_dev);
	f->private_data = data;
	return 0;
}

static ssize_t adxl345_read(struct file* f, char __user* user_buf, size_t count, loff_t* off)
{
	struct adxl345_data* data;
	struct adxl345_accel accel;

	int ret;

	data = f->private_data;

	if(count < sizeof(accel))
	{
		return -EINVAL;
	}

	if(mutex_lock_interruptible(&data->lock))
	{
		return -ERESTARTSYS;
	}

	ret = adxl345_read_acceleration(data->client, &accel.x, &accel.y, &accel.z);

	mutex_unlock(&data->lock);

	if(ret < 0)
	{
		return ret;
	}

	if(copy_to_user(user_buf, &accel, sizeof(accel)))
	{
		return -EFAULT;
	}

	*off += sizeof(accel);

	return sizeof(accel);
}


static ssize_t acceleration_show(struct device* dev, struct device_attribute* attr, char* buf)
{
	struct adxl345_data* data = dev_get_drvdata(dev);
	s16 x,y,z;
	int ret;

	ret = adxl345_read_acceleration(data->client,&x,&y,&z);
	if(ret < 0)
	{
		return ret;
	}

	return sysfs_emit(buf, "X:%d, Y:%d, Z:%d \n", x,y,z);
}

static DEVICE_ATTR_RO(acceleration);

static ssize_t device_id_show(struct device* dev, struct device_attribute* attr, char* buf)
{
	struct adxl345_data* data = dev_get_drvdata(dev);

	return sysfs_emit(buf, "0x%02X\n", data->device_id);
}

static DEVICE_ATTR_RO(device_id);

static struct attribute* adxl345_attributes[] = {
	&dev_attr_device_id.attr,
	&dev_attr_acceleration.attr,
	NULL,
};

static const struct attribute_group adxl345_attribute_group = {
	.attrs = adxl345_attributes,
};


static const struct file_operations adxl345_fops = {
	.owner = THIS_MODULE,
	.read = adxl345_read,
	.open = adxl345_open,
	.unlocked_ioctl = adxl345_ioctl,
};

static int adxl345_probe(struct i2c_client* client)
{
	struct adxl345_data* data;
	int ret;

	dev_info(&client->dev, "ADXL345 probe started\n");

	if(!i2c_check_functionality(client->adapter, I2C_FUNC_SMBUS_READ_BYTE_DATA))
	{
		dev_err(&client->dev, "SMBus byte-data transactions not supported\n");
		return -EOPNOTSUPP;
	}

	data = devm_kzalloc(&client->dev, sizeof(*data), GFP_KERNEL);

	mutex_init(&data->lock);

	if(!data)
	{
		return -ENOMEM;
	}

	data->client = client;

	ret = alloc_chrdev_region(&data->devt, 0, 1, "adxl345");
	if(ret < 0)
	{
		dev_err(&client->dev, "Failed to allocate device number\n");
		return ret;
	}

	MAJOR(data->devt);
	MINOR(data->devt);

	cdev_init(&data->char_dev, &adxl345_fops);
	data->char_dev.owner = THIS_MODULE;

	ret = cdev_add(&data->char_dev, data->devt, 1);

	if(ret < 0)
	{
		dev_err(&client->dev, "Failed to add character device\n");
		unregister_chrdev_region(data->devt, 1);
		return ret;
	}

	data->dev_class = class_create("adxl345");
	if(IS_ERR(data->dev_class))
	{
		ret = PTR_ERR(data->dev_class);
		dev_err(&client->dev, "Failed to create device class\n");
		cdev_del(&data->char_dev);
		unregister_chrdev_region(data->devt, 1);
		return ret;
	}

	data->char_device = device_create(data->dev_class, &client->dev, data->devt, NULL, "adxl345");

	if(IS_ERR(data->char_device))
	{
		ret = PTR_ERR(data->char_device);
		dev_err(&client->dev, "Failed to create device\n");
		class_destroy(data->dev_class);
		cdev_del(&data->char_dev);
		unregister_chrdev_region(data->devt, 1);
		return ret;
	}

	i2c_set_clientdata(client,data);

	ret = adxl345_read_device_id(client);
	if(ret < 0)
	{
		return ret;
	}

	data->device_id = ret;
	data->range = ADXL345_RANGE_2G;

	dev_info(&client->dev, "ADXL345 device id: 0X%02X\n", data->device_id);

	if(data->device_id != ADXL345_DEVID)
	{
		dev_err(&client->dev, "Unexpected device id\n");
		return -ENODEV;
	}

	if(!i2c_check_functionality(client->adapter, I2C_FUNC_SMBUS_READ_I2C_BLOCK | I2C_FUNC_SMBUS_WRITE_BYTE_DATA))
	{
		dev_err(&client->dev, "Required I2C operatios not supported \n");
		return -EOPNOTSUPP;
	}

	ret = i2c_smbus_write_byte_data(client, ADXL345_REG_POWER_CTL, ADXL345_MEASURE);
	if(ret < 0)
	{
		dev_err(&client->dev, "Failed to enable measurement mode\n");
		return ret;
	}

	ret = i2c_smbus_write_byte_data(client, ADXL345_REG_DATA_FORMAT, ADXL345_RANGE_2G);

	if(ret < 0)
	{
		dev_err(&client->dev, "Failed to configure measurement range\n");
		return ret;
	}

	ret = sysfs_create_group(&client->dev.kobj, &adxl345_attribute_group);

	if(ret)
	{
		return ret;
	}

	dev_info(&client->dev, "ADCL345 successfully initialized\n");

	return 0;
}

static void adxl345_remove(struct i2c_client* client)
{
	struct adxl345_data*   data = i2c_get_clientdata(client);

	sysfs_remove_group(&client->dev.kobj, &adxl345_attribute_group);

	device_destroy(data->dev_class, data->devt);

	class_destroy(data->dev_class);

	cdev_del(&data->char_dev);

	unregister_chrdev_region(data->devt, 1);

	dev_info(&client->dev, "ADXL345 removed\n");
}

static const struct of_device_id adxl345_of_match[] = {
	{.compatible = "adi,adxl345"},
	{}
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
