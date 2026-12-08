Excellent! You've successfully built, loaded, and unloaded your first ARM64 Linux kernel module in QEMU.

Now let's build something more interesting: **a Linux character device driver that communicates with a user-space application.**

This is an important milestone because you'll learn how a Linux application communicates with kernel code through `/dev` device files.

# **Step 3 – Implement a character device driver**

## **1. Understand the architecture**

Our goal is to create a device called `/dev/mydevice`.

A user-space application will be able to:

- Open the device.
- Write a message to the device.
- Read the message back.
- Close the device.

The architecture will look like this:

**User-space application**

my_app.c

`open()` · `write()` · `read()` · `close()`

**Device file**

# **/dev/mydevice**

**Character device driver**

mydevice.c

`file_operations`

**Kernel memory buffer**

Stores the message written by the application

For this first driver, we won't access real hardware. We'll use a memory buffer inside the kernel.

This lets us understand the Linux driver framework before introducing GPIO, UART or other hardware.

## **2. Understand major and minor numbers**

Every Linux character device is identified by two numbers:

- **Major number:** Identifies the driver.
- **Minor number:** Identifies a particular device handled by that driver.

For example:

```
/dev/mydevice
Major: 240
Minor: 0
```

The major number is used by the kernel to associate a device number with its registered character device driver. The minor number helps the driver distinguish individual devices.

We'll dynamically allocate the major number rather than hardcoding one.

## **3. Implement the driver**

Create a new file:

```
~/embedded-linux-project/kernel/linux-6.6/mydevice.c
```

Use the following implementation:

```

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/device.h>
#include <linux/mutex.h>

#define DEVICE_NAME "mydevice"
#define BUFFER_SIZE 256

static dev_t device_number;
static struct cdev my_cdev;
static struct class *my_class;
static struct device *my_device;

static char device_buffer[BUFFER_SIZE];
static size_t buffer_length;

static DEFINE_MUTEX(device_mutex);

static int mydevice_open(struct inode *inode, struct file *file)
{
    pr_info("mydevice: device opened\n");
    return 0;
}

static int mydevice_release(struct inode *inode, struct file *file)
{
    pr_info("mydevice: device closed\n");
    return 0;
}

static ssize_t mydevice_read(struct file *file,
                             char __user *user_buffer,
                             size_t count,
                             loff_t *offset)
{
    ssize_t bytes_to_copy;
    ssize_t ret;

    if (mutex_lock_interruptible(&device_mutex))
        return -ERESTARTSYS;

    if (*offset >= buffer_length) {
        ret = 0;
        goto out;
    }

    bytes_to_copy = min_t(size_t, count,
                          buffer_length - *offset);

    if (copy_to_user(user_buffer,
                     device_buffer + *offset,
                     bytes_to_copy)) {
        ret = -EFAULT;
        goto out;
    }

    *offset += bytes_to_copy;
    ret = bytes_to_copy;

out:
    mutex_unlock(&device_mutex);
    return ret;
}

static ssize_t mydevice_write(struct file *file,
                              const char __user *user_buffer,
                              size_t count,
                              loff_t *offset)
{
    ssize_t bytes_to_copy;

    if (mutex_lock_interruptible(&device_mutex))
        return -ERESTARTSYS;

    bytes_to_copy = min_t(size_t, count, BUFFER_SIZE);

    if (copy_from_user(device_buffer,
                       user_buffer,
                       bytes_to_copy)) {
        mutex_unlock(&device_mutex);
        return -EFAULT;
    }

    buffer_length = bytes_to_copy;

    mutex_unlock(&device_mutex);

    pr_info("mydevice: received %zd bytes\n", bytes_to_copy);

    return bytes_to_copy;
}

static const struct file_operations my_fops = {
    .owner = THIS_MODULE,
    .open = mydevice_open,
    .release = mydevice_release,
    .read = mydevice_read,
    .write = mydevice_write,
};

static int __init mydevice_init(void)
{
    int ret;

    ret = alloc_chrdev_region(&device_number, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        pr_err("mydevice: failed to allocate device number\n");
        return ret;
    }

    cdev_init(&my_cdev, &my_fops);
    my_cdev.owner = THIS_MODULE;

    ret = cdev_add(&my_cdev, device_number, 1);
    if (ret < 0)
        goto unregister_device;

    my_class = class_create(DEVICE_NAME);
    if (IS_ERR(my_class)) {
        ret = PTR_ERR(my_class);
        goto delete_cdev;
    }

    my_device = device_create(my_class, NULL,
                              device_number, NULL, DEVICE_NAME);

    if (IS_ERR(my_device)) {
        ret = PTR_ERR(my_device);
        goto destroy_class;
    }

    pr_info("mydevice: registered successfully\n");
    pr_info("mydevice: major=%d minor=%d\n",
            MAJOR(device_number), MINOR(device_number));

    return 0;

destroy_class:
    class_destroy(my_class);

delete_cdev:
    cdev_del(&my_cdev);

unregister_device:
    unregister_chrdev_region(device_number, 1);

    return ret;
}

static void __exit mydevice_exit(void)
{
    device_destroy(my_class, device_number);
    class_destroy(my_class);

    cdev_del(&my_cdev);
    unregister_chrdev_region(device_number, 1);

    pr_info("mydevice: unregistered\n");
}

module_init(mydevice_init);
module_exit(mydevice_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learner");
MODULE_DESCRIPTION("Simple Linux character device driver");

```

## **4. Update the Makefile**

In the same directory, update your existing external-module Makefile:

```
obj-m += mydevice.o

KDIR := $(HOME)/embedded-linux-project/kernel/linux-6.6

ARCH := arm64
CROSS_COMPILE := aarch64-linux-gnu-

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
```

Build the driver:

```
make clean
make
```

Verify the output:

```
file mydevice.ko
```

You should see an ARM aarch64 relocatable ELF object.

## **5. Copy the driver into your QEMU root filesystem**

On your Ubuntu host:

```
mkdir -p ~/embedded-linux-project/rootfs/lib/modules/6.6.0

cp mydevice.ko \
~/embedded-linux-project/rootfs/lib/modules/6.6.0/
```

Regenerate your initramfs:

```
cd ~/embedded-linux-project/rootfs

sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

Restart QEMU using your existing boot command.

## **6. Load the driver**

Inside QEMU:

```
insmod /lib/modules/6.6.0/mydevice.ko
```

Check the kernel logs:

```
dmesg | tail
```

Expected output:

```
mydevice: registered successfully
mydevice: major=240 minor=0
```

The actual major number may be different because we allocated it dynamically.

Now check whether the device exists:

```
ls -l /dev/mydevice
```

You should see something similar to:

```
crw------- 1 root root 240, 0 /dev/mydevice
```

The permissions and major number may differ.

**Why did&#x20;**`/dev/mydevice`**&#x20;appear automatically?**

Our driver called:

```
device_create(my_class, NULL, device_number,
              NULL, DEVICE_NAME);
```

This registers the device with the kernel device model. Because we mounted `devtmpfs` in your init script, the kernel automatically creates the corresponding device node.

## **7. Test communication with the driver**

Now comes the interesting part!

Inside QEMU, execute:

```
echo "Hello from user space" > /dev/mydevice
```

Then read the data:

```
cat /dev/mydevice
```

Expected output:

```
Hello from user space
```

Check the kernel log:

```
dmesg | tail
```

You should see messages indicating that the device was opened, written to, and read from.



Expected result

&#x20;Your user-space application (the shell commands) has successfully communicated with your custom kernel driver.



## **8. Understand what happens internally**

When you execute:

```
echo "Hello from user space" > /dev/mydevice
```

The following sequence occurs:

1. The shell opens `/dev/mydevice`.
2. The kernel identifies the character device using its major and minor numbers.
3. The kernel dispatches the write operation to `mydevice_write()`.
4. `copy_from_user()` copies the data from user memory into the driver's kernel buffer.
5. The driver returns the number of bytes written.
6. The file is closed.

When you execute:

```
cat /dev/mydevice
```

The kernel invokes `mydevice_read()`, which uses `copy_to_user()` to transfer the buffer contents back to user space.

This is the fundamental mechanism used by many Linux character device drivers.

## **9. A few important concepts in our driver**

| Function / structure    | Purpose                                                 |
| ----------------------- | ------------------------------------------------------- |
| `alloc_chrdev_region()` | Allocates a major/minor number range                    |
| `cdev_init()`           | Associates the character device with file operations    |
| `cdev_add()`            | Registers the character device                          |
| `class_create()`        | Creates a device class                                  |
| `device_create()`       | Registers the device and enables devtmpfs node creation |
| `copy_from_user()`      | Copies data from user space to kernel space             |
| `copy_to_user()`        | Copies data from kernel space to user space             |
| `cdev_del()`            | Removes the character device                            |

One detail worth remembering: `copy_from_user()` and `copy_to_user()` are necessary because user-space pointers cannot safely be treated like ordinary kernel pointers.

Also, our driver uses a mutex to protect the shared buffer against concurrent access.

# **Your checkpoint**

Please complete these experiments:

1. Build and load `mydevice.ko`.
2. Verify that `/dev/mydevice` appears.
3. Write a message using `echo`.
4. Read it using `cat`.
5. Check the kernel logs.
6. Unload the driver:

```
rmmod mydevice
```

Then check:

```
ls /dev/mydevice
```

The device node should disappear.



Great! Since your character device is working, let's extend it with `ioctl()`.

So far, your driver supports two generic operations:

- `read()` — retrieve data from the device.
- `write()` — send data to the device.

But what if user space needs to configure the device, reset its internal buffer, or retrieve device-specific information? That's where `ioctl()` comes in.

# **1. What is ioctl()?**

`ioctl` stands for *input/output control*. It provides a way for a user-space application to send device-specific commands to a kernel driver.

For example, imagine your `/dev/mydevice` supports these operations:

| Command                | Purpose                         |
| ---------------------- | ------------------------------- |
| `MYDEVICE_RESET`       | Clear the device buffer         |
| `MYDEVICE_GET_BUFSIZE` | Retrieve the buffer capacity    |
| `MYDEVICE_SET_VALUE`   | Configure a value in the driver |

Unlike `read()` and `write()`, which primarily transfer streams of bytes, `ioctl()` lets you define specific operations.

The flow looks like this:

**User-space application**

ioctl(fd, MYDEVICE_RESET, ...)

System call

**Linux kernel**

VFS → your driver's unlocked_ioctl()

**Your driver**

Execute the requested operation

# **2. How do we implement ioctl() in our driver?**

Linux provides macros to define ioctl command numbers. You should use these rather than inventing arbitrary command numbers.

The most common macros are:

| Macro   | Data direction  | Meaning                   |
| ------- | --------------- | ------------------------- |
| `_IO`   | No data         | Command without arguments |
| `_IOR`  | Kernel → user   | Driver returns data       |
| `_IOW`  | User → kernel   | Application sends data    |
| `_IOWR` | Both directions | Data travels both ways    |

For our first implementation, let's support three commands:

1. `MYDEVICE_RESET` — clear the device buffer.
2. `MYDEVICE_GET_BUFSIZE` — return the buffer capacity.
3. `MYDEVICE_SET_VALUE` — let user space configure a value stored in the driver.

## **Step 1: Create a shared header**

Create `mydevice_ioctl.h`. Both the kernel driver and user-space application will include this file.

```
#ifndef MYDEVICE_IOCTL_H
#define MYDEVICE_IOCTL_H

#include <linux/ioctl.h>
#include <linux/types.h>

#define MYDEVICE_MAGIC 'M'

#define MYDEVICE_RESET \
    _IO(MYDEVICE_MAGIC, 1)

#define MYDEVICE_GET_BUFSIZE \
    _IOR(MYDEVICE_MAGIC, 2, __u32)

#define MYDEVICE_SET_VALUE \
    _IOW(MYDEVICE_MAGIC, 3, __u32)

#endif
```

A few details:

- `MYDEVICE_MAGIC` identifies the driver family. It helps avoid command-number collisions.
- The second argument is the command number.
- The third argument, when present, describes the data type being transferred.
- `_IOR` and `_IOW` encode the data direction and size into the command number.

Importantly, the direction is described from the kernel driver's perspective: `_IOR` means the kernel returns data to user space, while `_IOW` means user space sends data to the kernel.

## **Step 2: Extend the kernel driver**

Open your existing `mydevice.c`.

First, include the new header and add a variable to store the configured value:

```
#include "mydevice_ioctl.h"

static __u32 configured_value;
```

Now implement the ioctl handler:

```
static long mydevice_ioctl(struct file *file,
                           unsigned int cmd,
                           unsigned long arg)
{
    __u32 value;

    switch (cmd) {

    case MYDEVICE_RESET:

        if (mutex_lock_interruptible(&device_mutex))
            return -ERESTARTSYS;

        memset(device_buffer, 0, BUFFER_SIZE);
        buffer_length = 0;

        mutex_unlock(&device_mutex);

        pr_info("mydevice: buffer reset\n");
        break;

    case MYDEVICE_GET_BUFSIZE:

        value = BUFFER_SIZE;

        if (copy_to_user((__u32 __user *)arg,
                         &value,
                         sizeof(value))) {
            return -EFAULT;
        }

        break;

    case MYDEVICE_SET_VALUE:

        if (copy_from_user(&value,
                           (__u32 __user *)arg,
                           sizeof(value))) {
            return -EFAULT;
        }

        configured_value = value;

        pr_info("mydevice: configured value = %u\n",
                configured_value);
        break;

    default:
        return -ENOTTY;
    }

    return 0;
}
```

Notice how we use `copy_to_user()` and `copy_from_user()` again. The `arg` parameter is supplied by user space, so we must not dereference it directly in kernel code.

Next, add the ioctl handler to your existing `file_operations` structure:

```
static const struct file_operations my_fops = {
    .owner          = THIS_MODULE,
    .open           = mydevice_open,
    .release        = mydevice_release,
    .read            = mydevice_read,
    .write           = mydevice_write,
    .unlocked_ioctl  = mydevice_ioctl,
};
```

`unlocked_ioctl` is the modern interface for implementing ioctl handlers in a character driver. The kernel calls it when a user-space application invokes `ioctl()` on your device.

## **Step 3: Write a user-space application**

Create `ioctl_test.c`:

```
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include "mydevice_ioctl.h"

int main(void)
{
    int fd;
    __u32 value;

    fd = open("/dev/mydevice", O_RDWR);

    if (fd < 0) {
        perror("open");
        return 1;
    }

    /* 1. Get device buffer capacity */
    if (ioctl(fd, MYDEVICE_GET_BUFSIZE, &value) < 0) {
        perror("MYDEVICE_GET_BUFSIZE");
        close(fd);
        return 1;
    }

    printf("Device buffer capacity: %u bytes\n", value);

    /* 2. Configure a value in the driver */
    value = 1234;

    if (ioctl(fd, MYDEVICE_SET_VALUE, &value) < 0) {
        perror("MYDEVICE_SET_VALUE");
        close(fd);
        return 1;
    }

    printf("Configured value: %u\n", value);

    /* 3. Reset the device buffer */
    if (ioctl(fd, MYDEVICE_RESET) < 0) {
        perror("MYDEVICE_RESET");
        close(fd);
        return 1;
    }

    printf("Device buffer reset successfully\n");

    close(fd);

    return 0;
}
```

Notice the different arguments:

```
ioctl(fd, MYDEVICE_GET_BUFSIZE, &value);
ioctl(fd, MYDEVICE_SET_VALUE, &value);
ioctl(fd, MYDEVICE_RESET);
```

For the first two commands, we pass a pointer to a value. For the reset command, no additional argument is needed.

## **Step 4: Build everything**

Build the kernel module using your existing Makefile:

```
make clean
make
```

Cross-compile the user-space application:

```
aarch64-linux-gnu-gcc -static ioctl_test.c -o ioctl_test
```

Copy the module and application into your root filesystem:

```
cp mydevice.ko ~/embedded-linux-project/rootfs/lib/modules/6.6.0/

cp ioctl_test ~/embedded-linux-project/rootfs/root/
```

Regenerate your initramfs as before:

```
cd ~/embedded-linux-project/rootfs

sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

## **Step 5: Test inside QEMU**

Boot your existing QEMU system and execute:

```
insmod /lib/modules/6.6.0/mydevice.ko

/root/ioctl_test
```

Expected output:

```
Device buffer capacity: 256 bytes
Configured value: 1234
Device buffer reset successfully
```

Check the kernel logs:

```
dmesg | tail
```

You should see messages similar to:

```
mydevice: registered successfully
mydevice: configured value = 1234
mydevice: buffer reset
```

You can also verify that reset really clears the buffer:

```
echo "Hello Linux" > /dev/mydevice
cat /dev/mydevice

/root/ioctl_test

cat /dev/mydevice
```

The final `cat` should print nothing because the reset command cleared the buffer.

# **3. Understand what happens internally**

When your application executes:

```
ioctl(fd, MYDEVICE_GET_BUFSIZE, &value);
```

the flow is:

1. The C library invokes the `ioctl` system call.
2. The kernel identifies the file associated with `fd`.
3. The VFS finds the driver's `unlocked_ioctl` callback.
4. Your `mydevice_ioctl()` function receives the command and argument.
5. Your driver executes the requested operation.
6. The result is copied back to user space using `copy_to_user()`.

One important detail: `ioctl()` is not a replacement for `read()` and `write()`. It complements them by providing device-specific control operations.

## **Your checkpoint**

Before moving on, I'd like you to implement and test these three commands.

One question to think about:

**Why do we use&#x20;**`_IOR`**&#x20;for&#x20;**`MYDEVICE_GET_BUFSIZE`**, but&#x20;**`_IOW`**&#x20;for&#x20;**`MYDEVICE_SET_VALUE`**?**


Excellent! Now you've successfully implemented and tested:

- `open()`, `read()`, `write()`, `release()`
- `copy_to_user()` and `copy_from_user()`
- `ioctl()` with `_IO`, `_IOR`, and `_IOW`
- Communication between a user-space application and a kernel driver.

Let's move to the next important topic: **synchronization and concurrency in Linux device drivers.**

# **Next topic: Concurrency in character device drivers**

This is particularly important because Linux is a multitasking operating system. Multiple processes can access the same device simultaneously.

Imagine two applications:

- Application A writes `Hello` to `/dev/mydevice`.
- Application B writes `World` to `/dev/mydevice`.
- Both applications access the device at almost exactly the same time.

Without proper synchronization, they could overwrite shared data or observe inconsistent state.

## **1. Understand the problem**

Your current driver already uses:

```
static DEFINE_MUTEX(device_mutex);
```

And protects shared data using:

```
mutex_lock(&device_mutex);

/* Access shared device data */

mutex_unlock(&device_mutex);
```

This ensures that only one thread at a time can access the protected section.

## **2. Our next practical experiment**

We'll create two independent user-space processes that write to the same device simultaneously.

Then we'll investigate:

1. What happens without a mutex?
2. What changes when we use a mutex?
3. What is the difference between a mutex and a spinlock?
4. Why must we not sleep while holding a spinlock?

We'll also examine the Linux kernel's synchronization mechanisms and when to use each.




Good choice. Before experimenting with synchronization in kernel drivers, it's important to understand why these mechanisms exist and when to use them.

Since you've already worked with FreeRTOS on ESP32 and STM32, I'll occasionally compare Linux synchronization mechanisms with FreeRTOS concepts.

# **1. Why do we need synchronization?**

Linux is a multitasking operating system. Multiple processes and threads can execute concurrently.

Consider our character device driver. It has shared variables:

```
static char device_buffer[256];
static size_t buffer_length;
static __u32 configured_value;
```

These variables are shared by all processes accessing `/dev/mydevice`.

Imagine two processes writing to the device simultaneously.

**Without synchronization**

**Process A**

Writes "HELLO"

**Process B**

Writes "WORLD"

**Shared device_buffer**

Both processes modify the same memory

Possible race condition

For example, consider this operation:

```
device_buffer[0] = 'H';
device_buffer[1] = 'E';
device_buffer[2] = 'L';
device_buffer[3] = 'L';
device_buffer[4] = 'O';

buffer_length = 5;
```

If another process modifies the same buffer between these operations, the resulting data may be inconsistent.

This is called a **race condition**.

A race condition occurs when the result of an operation depends on the unpredictable timing or ordering of concurrent execution.

# **2. Critical sections**

A critical section is a section of code that accesses shared resources and must be protected against conflicting concurrent access.

For example:

```
mutex_lock(&device_mutex);

memcpy(device_buffer, data, length);
buffer_length = length;

mutex_unlock(&device_mutex);
```

Here, the critical section consists of:

```
memcpy(device_buffer, data, length);
buffer_length = length;
```

The mutex ensures that another thread trying to acquire the same mutex must wait until it becomes available.

The important concept is that **all code paths accessing the protected shared data must follow the same synchronization rules**.

# **3. Mutex**

A mutex (mutual exclusion) is a synchronization mechanism that allows only one thread at a time to enter a protected critical section.

Linux kernel example:

```
static DEFINE_MUTEX(my_mutex);

static void my_function(void)
{
    mutex_lock(&my_mutex);

    /* Critical section */

    mutex_unlock(&my_mutex);
}
```

The sequence is:

1. Thread A acquires the mutex.
2. Thread B attempts to acquire the same mutex.
3. Thread B blocks and waits.
4. Thread A finishes and releases the mutex.
5. Thread B acquires the mutex and continues.

**Mutex execution example**

**Thread A**

Lock acquired

Executing critical section

**Thread B**

Blocked

Waiting for mutex

Thread A unlocks

**Thread A**

Finished

**Thread B**

Lock acquired

Enters critical section

### **Important properties of a mutex**

- The owner must release it.
- A thread waiting for a mutex can sleep.
- It must not be used from interrupt context.
- It is suitable for protecting shared data when the critical section may take some time.

You already used this mechanism in your character driver:

```
if (mutex_lock_interruptible(&device_mutex))
    return -ERESTARTSYS;
```

`mutex_lock_interruptible()` allows a waiting thread to be interrupted by a signal.

# **4. Spinlock**

A spinlock also provides mutual exclusion, but its behavior is different.

When a thread tries to acquire a spinlock that is already held, it does not sleep. Instead, it repeatedly checks whether the lock has become available.

This is called *busy waiting*.

Linux kernel example:

```
static DEFINE_SPINLOCK(my_lock);

static void my_function(void)
{
    spin_lock(&my_lock);

    /* Critical section */

    spin_unlock(&my_lock);
}
```

Imagine:

- Thread A acquires the spinlock.
- Thread B tries to acquire it.
- Thread B continuously checks the lock.
- Thread A releases it.
- Thread B acquires it.

**Spinlock execution example**

**Thread A**

Owns lock

Executing critical section

**Thread B**

Spinning

Continuously checks lock

Thread A releases the lock → Thread B acquires it.

### **Why do we need spinlocks if we already have mutexes?**

Consider an interrupt handler.

An interrupt handler cannot sleep. It needs to execute quickly and return.

A mutex is unsuitable because acquiring it may cause the current execution context to sleep.

A spinlock, however, can be used in appropriate interrupt-context synchronization patterns.

For example, imagine a network driver where:

- The normal execution context modifies a shared hardware descriptor structure.
- An interrupt handler also accesses that structure.
- Both must coordinate access.

A spinlock can protect the shared data.

### **Important properties of spinlocks**

- They do not sleep while waiting.
- They are intended for very short critical sections.
- They can be used in interrupt context, with the appropriate locking variant.
- Holding them too long wastes CPU time.
- You must not call potentially sleeping functions while holding them.

# **5. Mutex vs spinlock**

This is one of the most important comparisons in Linux kernel programming.

| Property                             | Mutex                            | Spinlock                     |
| ------------------------------------ | -------------------------------- | ---------------------------- |
| Waiting behavior                     | Sleeps/blocks                    | Busy waits                   |
| Can sleep while waiting?             | Yes                              | No                           |
| Suitable for long critical sections? | Yes, if appropriate              | No                           |
| Usable in interrupt context?         | No                               | Yes, with correct variant    |
| CPU consumption while waiting        | Generally low                    | Can be high                  |
| Typical usage                        | Device operations, configuration | Short shared-data protection |

A useful rule:

- Use a **mutex** when accessing shared data from process context and the operation may take time.
- Use a **spinlock** when the critical section must be extremely short and sleeping is not allowed.

Do not assume spinlocks are automatically faster. If contention exists, busy waiting can be significantly more expensive.

# **6. What is interrupt disabling, and how does it relate to spinlocks?**

There is one subtle problem worth understanding.

Imagine:

1. A normal kernel function acquires a spinlock.
2. An interrupt occurs on the same CPU.
3. The interrupt handler attempts to acquire the same spinlock.
4. The interrupt handler spins forever because the interrupted function cannot resume to release the lock.

This creates a deadlock.

Linux provides:

```
unsigned long flags;

spin_lock_irqsave(&my_lock, flags);

/* Critical section */

spin_unlock_irqrestore(&my_lock, flags);
```

This saves the previous interrupt state and disables local interrupts while holding the spinlock. On unlock, it restores the previous state.

This prevents the same CPU's interrupt handler from interrupting the protected section and trying to acquire the same lock.

There are also `spin_lock_irq()` and `spin_lock_bh()` variants for different contexts.

# **7. Other synchronization mechanisms**

Beyond mutexes and spinlocks, Linux provides several other mechanisms.

| Mechanism         | Main purpose                                                      |
| ----------------- | ----------------------------------------------------------------- |
| Semaphore         | Control access using a count; can allow multiple concurrent users |
| Completion        | Notify one execution context that an operation has finished       |
| Atomic operations | Safely update individual shared variables                         |
| Wait queue        | Allow threads to sleep until a condition becomes true             |
| RCU               | Efficiently read shared data with minimal reader-side locking     |

A few examples:

**Atomic operations**

```
atomic_t counter = ATOMIC_INIT(0);

atomic_inc(&counter);
```

This safely increments a shared counter without requiring a separate mutex for that individual operation.

**Wait queues**

Imagine a driver that receives data asynchronously. A process calls `read()` but no data is available yet. Instead of continuously polling, it can sleep on a wait queue until data arrives.

**Completions**

Useful when one execution context starts an operation and another execution context signals that it has completed.

# **8. Comparison with FreeRTOS**

Since you've worked with FreeRTOS, these concepts should look familiar.

| Linux kernel      | FreeRTOS equivalent                                                                       |
| ----------------- | ----------------------------------------------------------------------------------------- |
| Mutex             | FreeRTOS mutex semaphore                                                                  |
| Spinlock          | No direct general equivalent; resembles a very short busy-wait critical-section mechanism |
| Semaphore         | FreeRTOS semaphore                                                                        |
| Atomic operations | FreeRTOS/C atomic operations                                                              |
| Wait queue        | Queue/event-based task blocking patterns                                                  |
| Completion        | Binary semaphore or task notification pattern                                             |

One important difference: Linux has multiple execution contexts, including process context, softirq, hard IRQ and bottom-half processing. This makes choosing the correct synchronization mechanism particularly important.

# **9. Let's check your understanding**

Before we start writing the race-condition experiment, try these three questions.

**Question 1. A driver function accesses shared data and may need to wait for an operation that can sleep. Which mechanism is generally appropriate?**

Spinlock

Mutex

Atomic variable

**Correct**

A mutex permits sleeping while waiting. A spinlock does not.

**Question 2. An interrupt handler needs to protect a very short shared-data operation. Which mechanism is appropriate?**

Mutex

Spinlock with suitable IRQ handling

A normal sleepable semaphore

**Correct**

Interrupt context cannot sleep. A spinlock with appropriate interrupt-state handling can protect the shared data.

**Question 3. Thread A holds a spinlock. Thread B tries to acquire it. What does Thread B do?**

It sleeps until the lock is released

It repeatedly checks whether the lock is available

It terminates with an error

**Correct**

A spinlock uses busy waiting rather than sleeping.

Check answers

**Score: 3 / 3**

Once these concepts are clear, we'll move to a practical experiment in your QEMU environment: deliberately creating a race condition in your character driver and then fixing it with a mutex.



Perfect. Let's build a practical experiment using your existing `/dev/mydevice` character driver.

Our goal is to **create a race condition deliberately, observe the problem, and then fix it using a mutex**.

We'll do this in two stages:

1. Run the driver without synchronization and observe incorrect shared-data updates.
2. Add a mutex and verify that concurrent access is protected.

# **Lab 1: Understanding race conditions**

## **1. Define the experiment**

Imagine our character driver maintains a counter:

```
static int shared_counter = 0;
```

Every time a process writes to the device, the driver increments this counter.

We expect that if two processes each increment it 100,000 times, the final result should be:

\\[ 100000 + 100000 = 200000 \\]

But let's see what happens without synchronization.

## **2. Modify your character driver**

For this experiment, let's temporarily simplify the driver. Keep your existing device registration and cleanup code, but add the following counter and write handler.

Add:

```
static int shared_counter = 0;
```

Replace your existing `mydevice_write()` with:

```
static ssize_t mydevice_write(struct file *file,
                              const char __user *user_buffer,
                              size_t count,
                              loff_t *offset)
{
    int i;

    for (i = 0; i < 100000; i++) {
        shared_counter++;
    }

    return count;
}
```

And add a log to your existing `mydevice_read()` or create a simple read handler that returns the counter.

For simplicity, replace your existing read handler with:

```
static ssize_t mydevice_read(struct file *file,
                             char __user *user_buffer,
                             size_t count,
                             loff_t *offset)
{
    char result[32];
    int len;

    if (*offset > 0)
        return 0;

    len = snprintf(result, sizeof(result),
                   "%d\n", shared_counter);

    if (copy_to_user(user_buffer, result, len))
        return -EFAULT;

    *offset += len;

    return len;
}
```

For this first experiment, we intentionally do not use a mutex.

**Important:** This is deliberately unsafe demonstration code. Don't use it as a real driver implementation.

## **3. Create a user-space test application**

Create `race_test.c`:

```
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>

#define ITERATIONS 100000

int main(void)
{
    int fd;
    int i;

    fd = open("/dev/mydevice", O_WRONLY);

    if (fd < 0) {
        perror("open");
        return 1;
    }

    for (i = 0; i < 2; i++) {
        if (fork() == 0) {

            for (int j = 0; j < ITERATIONS; j++) {
                if (write(fd, "x", 1) < 0) {
                    perror("write");
                    exit(1);
                }
            }

            close(fd);
            exit(0);
        }
    }

    close(fd);

    wait(NULL);
    wait(NULL);

    return 0;
}
```

This creates two child processes. Each process calls the driver's `write()` operation 100,000 times.

Cross-compile it:

```
aarch64-linux-gnu-gcc -static race_test.c -o race_test
```

Add the missing header:

```
#include <sys/wait.h>
```

Copy it into your root filesystem:

```
cp race_test ~/embedded-linux-project/rootfs/root/
```

Regenerate your initramfs and boot QEMU.

## **4. Run the experiment**

Inside QEMU:

```
insmod /lib/modules/6.6.0/mydevice.ko

/root/race_test

cat /dev/mydevice
```

What should we expect?

Each child performs 100,000 writes, and each write increments the counter once.

Therefore:

Expected counter

# **200,000**

2 processes × 100,000 increments

However, without synchronization, you may get a smaller number.

## **5. Why does this happen?**

Consider this C statement:

```
shared_counter++;
```

It looks like one operation, but conceptually it involves three steps:

```
1. Read shared_counter
2. Add 1
3. Write the result back
```

Imagine the counter initially contains 10.

| Execution order | Process A   | Process B   |
| --------------- | ----------- | ----------- |
| 1               | Reads 10    |             |
| 2               |             | Reads 10    |
| 3               | Adds 1 → 11 |             |
| 4               |             | Adds 1 → 11 |
| 5               | Writes 11   |             |
| 6               |             | Writes 11   |

The expected result was 12, but the actual result is 11.

This is called a **lost update**.

One important detail: on a modern ARM64 CPU, the compiler or processor may optimize or reorder operations. The conceptual read-modify-write example illustrates the problem; the exact execution is not guaranteed.

# **Lab 2: Fix the race condition with a mutex**

Now let's fix it.

Add a mutex to the driver:

```
static DEFINE_MUTEX(counter_mutex);
```

Change the write handler:

```
static ssize_t mydevice_write(struct file *file,
                              const char __user *user_buffer,
                              size_t count,
                              loff_t *offset)
{
    int i;

    if (mutex_lock_interruptible(&counter_mutex))
        return -ERESTARTSYS;

    for (i = 0; i < 100000; i++) {
        shared_counter++;
    }

    mutex_unlock(&counter_mutex);

    return count;
}
```

Rebuild the module, copy it into your root filesystem, and regenerate initramfs.

Now run:

```
insmod /lib/modules/6.6.0/mydevice.ko

/root/race_test

cat /dev/mydevice
```

The expected result is now:

```
200000
```

The mutex ensures that only one process can execute the increment loop at a time.

**One more important point:** The read handler must also use the same mutex when reading `shared_counter`, so that reads and writes follow a consistent synchronization rule. Add locking around the counter access in `mydevice_read()` as well.

## **Your checkpoint**

Let's do this experiment incrementally.

First, implement the version **without the mutex** and run it.

Tell me:

1. What final counter value do you get?
2. Is it always the same when you execute the test multiple times?

Then we'll analyze your results and introduce the mutex version.

*One caveat:* Race conditions are timing-dependent. On your QEMU setup, the unsynchronized version might occasionally produce 200,000 anyway. That doesn't mean the code is safe; it means this particular run didn't expose the lost update.
