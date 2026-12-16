## Create a character device for user applications

The another way to provide the users/user applications the sensor data is via character device. We can create `/dev/adxl345` which user app can 

- open() – open the device.
- read() – retrieve sensor data.
- ioctl() – send commands or configure the sensor.
- close() – close the device.

This is intended to be a continuation of ![I2C_Driver](https://github.com/ishansheth/Embedded-Linux-RPI/blob/main/raspberry_pi_yocto_layer/meta-embedded/I2C_Driver.md)

Open the `adxl345.c` Device driver module file.

**Modify the driver data struct**

- Change `adxl345_data` to as shown below:

  ```
  #include <linux/cdev.h>
  #include <linux/device.h>

  struct adxl345_data
  {
      struct i2c_client *client;
      u8 device_id;
  
      dev_t devt;
      struct cdev cdev;
      struct class *class;
      struct device *char_device;
  };

  ```
  
  Here's what each field represents:
  
  devt	-> Holds the major and minor device numbers.
  
  cdev	-> Represents the character device inside the kernel.
  
  class	-> Represents the device class used for device management.
  
  char_device	-> Represents the device created under /dev.


**Understand the registration sequence**

There are several operations involved in creating a character device:
  1. Allocate a device number using alloc_chrdev_region().
  2. Initialize the character device using cdev_init().
  3. Register it using cdev_add().
  4. Create a device class using class_create().
  5. Create the device using device_create().

**Allocate a device number**

Linux identifies character devices using two numbers:
- Major number: identifies the driver.
- Minor number: identifies a particular device handled by that driver.

For now, we'll let Linux dynamically allocate these numbers rather than choosing a fixed major number.

Add the below code inside the `probe()` function, after allocating and initializing data:

```
ret = alloc_chrdev_region(&data->devt, 0, 1, "adxl345");

if (ret < 0)
{
    dev_err(&client->dev, "Failed to allocate device number\n");
    return ret;
}
```

The arguments mean:

&data->devt	  -> Receives the allocated device number.

0	            -> Starting minor number.

1	            -> Number of devices to allocate.

"adxl345"	-> Device name shown in /proc/devices.

You can inspect allocated character-device numbers using: `cat /proc/devices`


**Initialize and register the character device**

Linux provides two functions for this:
- cdev_init() initializes the character-device object.
- cdev_add() registers it with the kernel.

First, we need a `file_operations` structure. Add this above your probe() function:

```
static const struct file_operations adxl345_fops = {
    .owner = THIS_MODULE,
};

```

Now, immediately after your successful `alloc_chrdev_region()` call in probe(), add:

```
cdev_init(&data->char_dev, &adxl345_fops);

data->char_dev.owner = THIS_MODULE;

ret = cdev_add(&data->char_dev, data->devt, 1);

if (ret < 0)
{
    dev_err(&client->dev, "Failed to add character device\n");
    unregister_chrdev_region(data->devt, 1);
    return ret;
}

```

- What happens here?
  
  cdev_init() : Connects your struct cdev to the file_operations callbacks.
  
  cdev_add() : Makes the character device available to the kernel using its major/minor number.
  
  An important distinction: `cdev_add()` does not create `/dev/adxl345`. It registers the character device with the kernel. We'll create the device-model object in the next step.


**Create the device class and device**

We need two more kernel APIs:
1. class_create() – creates a device class.
2. device_create() – creates a device associated with that class.

Add the following code in your probe() function, immediately after successful cdev_add().

```
data->dev_class = class_create("adxl345");

if (IS_ERR(data->dev_class))
{
    ret = PTR_ERR(data->dev_class);
    dev_err(&client->dev, "Failed to create device class\n");

    cdev_del(&data->char_dev);
    unregister_chrdev_region(data->devt, 1);

    return ret;
}
```

Then create the device:

```
data->char_device = device_create(data->dev_class,
                                  &client->dev,
                                  data->devt,
                                  NULL,
                                  "adxl345");

if (IS_ERR(data->char_device))
{
    ret = PTR_ERR(data->char_device);
    dev_err(&client->dev, "Failed to create device\n");

    class_destroy(data->dev_class);
    cdev_del(&data->char_dev);
    unregister_chrdev_region(data->devt, 1);

    return ret;
}
```

- What does `device_create()` do?
 
  data->dev_class	: The class to which the device belongs.
  
  &client->dev : Parent device (the I2C device).
  
  data->devt : Major/minor device number.
  
  NULL : Optional driver-specific data.
  
  "adxl345" :	Device name.

  The expected result is: `/dev/adxl345`

- Verify:

  `ls -l /dev/adxl345`

  `cat /proc/devices`


**Implement the read() callback**

- Define the data structure

  ```
  struct adxl345_accel {
    s16 x;
    s16 y;
    s16 z;
  };

  ```
  
  This represents the binary data exchanged between the kernel and userspace.

  When your userspace application executes: `read(fd, &accel_data, sizeof(accel_data));`

- Add `read() callback`

  ```
    static ssize_t adxl345_read(struct file *file,
                              char __user *user_buf,
                              size_t count,
                              loff_t *offset)
  {
      struct adxl345_data *data;
      struct adxl345_accel accel;
      int ret;

      data = file->private_data;
  
      if (count < sizeof(accel))
          return -EINVAL;
  
      ret = adxl345_read_acceleration(data->client,
                                      &accel.x,
                                      &accel.y,
                                      &accel.z);
      if (ret < 0)
          return ret;
  
      if (copy_to_user(user_buf, &accel, sizeof(accel)))
          return -EFAULT;
  
      return sizeof(accel);
  }

  ```

- Understand `container_of()`

  This is an important Linux kernel concept.

  When a character device is opened, the kernel's inode contains a pointer to our struct cdev.

  We can retrieve the enclosing struct adxl345_data using:

  ```
  data = container_of(file->private_data,
                    struct adxl345_data, char_dev);

  ```

- Update `file_operations`

  ```
    static const struct file_operations adxl345_fops = {
      .owner = THIS_MODULE,
      .read  = adxl345_read,
    };

  ```

- Important: Only `read()` callback is not enough to call `open()` and `read()` from the user application. The `open()` callback implementation is necessary.


**Implement adxl345_open()**

  ```
    static int adxl345_open(struct inode *inode, struct file *file)
    {
        struct adxl345_data *data;
    
        data = container_of(inode->i_cdev,
                            struct adxl345_data, char_dev);
    
        file->private_data = data;
    
        return 0;
    }
  
  ```

  - Let's understand the two important operations:
  
    - inode->i_cdev : When the device is opened, the inode contains a pointer to the registered character device.
    
    - container_of() : Our struct cdev is embedded inside struct adxl345_data. We use container_of() to retrieve the parent structure.

  - Update file_operations

  ```
    static const struct file_operations adxl345_fops = {
      .owner = THIS_MODULE,
      .open  = adxl345_open,
      .read  = adxl345_read,
    };

  ```

**Update your remove function, clean up the resources**

```
static void adxl345_remove(struct i2c_client *client)
{
    struct adxl345_data *data = i2c_get_clientdata(client);

    sysfs_remove_group(&client->dev.kobj,
                       &adxl345_attribute_group);

    device_destroy(data->dev_class, data->devt);

    class_destroy(data->dev_class);

    cdev_del(&data->char_dev);

    unregister_chrdev_region(data->devt, 1);

    dev_info(&client->dev, "ADXL345 removed\n");
}

```

## Concurrency and multiple application access.

Currently, our driver allows multiple applications to open /dev/adxl345.

For example:
- Application A opens the device and reads acceleration.
- Application B opens the same device and reads acceleration.
- Both may attempt I2C transactions at nearly the same time.
 
The I2C subsystem handles bus-level serialization, but we should also protect our driver's own shared state and define how simultaneous sensor access should behave.

**Add a mutex to the device structure**

- Add: `#include <linux/mutex.h>`
- Extend your structure:

  ```
    struct adxl345_data
    {
        struct i2c_client *client;
        u8 device_id;
    
        dev_t devt;
        struct cdev char_dev;
        struct class *dev_class;
        struct device *char_device;
    
        struct mutex lock;
    };

  ```

- Initialize it in probe() after allocating data: `mutex_init(&data->lock);`
- Modify your adxl345_read() function

  ```
    if (mutex_lock_interruptible(&data->lock))
      return -ERESTARTSYS;
  
    ret = adxl345_read_acceleration(data->client,
                                  &accel.x,
                                  &accel.y,
                                  &accel.z);
  
    mutex_unlock(&data->lock);
    
    if (ret < 0)
        return ret;
  
  ```


## IOCTL for the ADXL345

IOCTL stands for Input/Output Control. It provides a way for userspace applications to send device-specific commands to a kernel driver.
  
**Define IOCTL commands**

First, create a header file named adxl345_ioctl.h in your driver source directory.

```
  #ifndef ADXL345_IOCTL_H
  #define ADXL345_IOCTL_H
  
  #include <linux/ioctl.h>
  #include <linux/types.h>
  
  #define ADXL345_IOC_MAGIC    'a'
  
  #define ADXL345_IOC_GET_DEVICE_ID \
      _IOR(ADXL345_IOC_MAGIC, 1, __u8)
  
  #define ADXL345_IOC_SET_RANGE \
      _IOW(ADXL345_IOC_MAGIC, 2, __u8)
  
  #define ADXL345_IOC_GET_RANGE \
      _IOR(ADXL345_IOC_MAGIC, 3, __u8)
  
  #endif

```

- What do _IOR and _IOW mean?
  - _IOR: Userspace reads data from the kernel.
  - _IOW: Userspace writes data to the kernel.
  - _IOWR: Data moves in both directions.
  - _IO: No data argument.
