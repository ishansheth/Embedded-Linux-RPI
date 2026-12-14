# GPIO Character device example

- myled.c

```
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/of.h>

struct myled {
	struct miscdevice misc;
	struct gpio_desc *gpio;
};

static ssize_t myled_write(struct file *f, const char __user *buf,
			   size_t len, loff_t *off)
{
	struct miscdevice *m = f->private_data;
	struct myled *led = container_of(m, struct myled, misc);
	char c;

	if (!len)
		return 0;
	if (copy_from_user(&c, buf, 1))
		return -EFAULT;

	switch (c) {
	case '0': gpiod_set_value_cansleep(led->gpio, 0); break;
	case '1': gpiod_set_value_cansleep(led->gpio, 1); break;
	default:  return -EINVAL;
	}
	return len;
}

static ssize_t myled_read(struct file *f, char __user *buf,
			  size_t len, loff_t *off)
{
	struct miscdevice *m = f->private_data;
	struct myled *led = container_of(m, struct myled, misc);
	char c = gpiod_get_value_cansleep(led->gpio) ? '1' : '0';

	if (*off || !len)
		return 0;
	if (copy_to_user(buf, &c, 1))
		return -EFAULT;
	*off = 1;
	return 1;
}

static const struct file_operations myled_fops = {
	.owner = THIS_MODULE,
	.write = myled_write,
	.read  = myled_read,
};

static void myled_unregister(void *data)
{
	misc_deregister(data);
}

static int myled_probe(struct platform_device *pdev)
{
	struct myled *led;
	int ret;

	led = devm_kzalloc(&pdev->dev, sizeof(*led), GFP_KERNEL);
	if (!led)
		return -ENOMEM;

	/* matches the "led-gpios" property in the device tree */
	led->gpio = devm_gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW);
	if (IS_ERR(led->gpio))
		return dev_err_probe(&pdev->dev, PTR_ERR(led->gpio),
				     "cannot get led gpio\n");

	led->misc.minor  = MISC_DYNAMIC_MINOR;
	led->misc.name   = "myled";
	led->misc.fops   = &myled_fops;
	led->misc.parent = &pdev->dev;

	ret = misc_register(&led->misc);
	if (ret)
		return ret;

	/* auto-cleanup, so no .remove callback is needed
	 * (its signature changed in kernel 6.11) */
	return devm_add_action_or_reset(&pdev->dev, myled_unregister,
					&led->misc);
}

static const struct of_device_id myled_of_match[] = {
	{ .compatible = "mycompany,myled" },
	{ }
};
MODULE_DEVICE_TABLE(of, myled_of_match);

static struct platform_driver myled_driver = {
	.probe = myled_probe,
	.driver = {
		.name = "myled",
		.of_match_table = myled_of_match,
	},
};
module_platform_driver(myled_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Simple GPIO LED driver");
```


# How `myled.c` works

## 1. The big picture

Three things are involved, and the driver is the glue between them:

| Thing | What it is | Where it lives |
|---|---|---|
| **Hardware** | The LED, resistor, and GPIO17 pin on the SoC | Physical board |
| **Device tree (DT) node** | A *description* of that hardware: "there is an LED on GPIO17" | Overlay, merged into the DT at boot |
| **Driver** | Code that knows how to operate a device of a given type | `myled.ko` |

The kernel doesn't know your LED exists unless the device tree says so, and the device tree can't do anything on its own. The driver provides the behavior, and the DT provides the facts (which pin, which polarity). That separation is why the same driver works on any board by changing only the DT.

## 2. What "device" means here

"Device" is used in three senses:

1. **Physical device**: the LED on the breadboard.
2. **DT node**: the `myled { ... }` block, a text description of the hardware.
3. **Kernel device object**: at boot the kernel turns that node into a `struct platform_device` (which embeds a `struct device`). This is what drivers bind to.

A **platform device** is the kernel's term for hardware that isn't discoverable by a bus protocol. A USB or PCI device announces itself with IDs, but a LED on a GPIO can't, so it must be described in the DT.

## 3. The device tree overlay

A base device tree describes the whole board (CPU, memory, GPIO controller, ...). An **overlay** is a small patch merged into it at boot. On the Pi, the VideoCore firmware does the merge when it reads `dtoverlay=myled` from `config.txt`, before handing the final tree to the kernel.

```dts
/dts-v1/;
/plugin/;                          // marks this as an overlay, not a full tree

/ {
	compatible = "brcm,bcm2835";   // firmware checks this matches the board

	fragment@0 {
		target-path = "/";         // where to attach: the root node
		__overlay__ {              // everything inside is added to the target
			myled {                // new node, becomes a platform device
				compatible = "mycompany,myled";
				led-gpios = <&gpio 17 0>;
			};
		};
	};
};
```

**What the overlay provides to the driver:**

- **`compatible = "mycompany,myled"`** is the matching key. It answers "which driver handles this node?"
- **`led-gpios = <&gpio 17 0>`** is a resource description, three cells:
  - `&gpio`: a *phandle*, a reference to the GPIO controller node in the base DT. (`dtc -@` records this symbolically, and the firmware resolves it against the base tree's `__symbols__` when merging.)
  - `17`: the line number on that controller (BCM17).
  - `0`: flags. `0` = `GPIO_ACTIVE_HIGH`, `1` = `GPIO_ACTIVE_LOW`.

Nothing else is passed. The driver learns *which* pin and *which polarity* from here, so there are no hardcoded GPIO numbers in `myled.c`.

## 4. End-to-end flow

```
Power on
  └─ Firmware reads config.txt, loads myled.dtbo, merges into base DT
       └─ Kernel boots, parses DT
            └─ Creates platform_device for the "myled" node (compatible="mycompany,myled")
                 └─ (device sits unbound, no driver yet)

insmod myled.ko  (or autoload via modprobe)
  └─ module_init → platform_driver_register(&myled_driver)
       └─ Driver core compares of_match_table against existing platform devices
            └─ "mycompany,myled" matches → calls myled_probe(pdev)
                 ├─ allocate struct myled
                 ├─ devm_gpiod_get(): parse led-gpios, claim GPIO17 as output, low
                 ├─ misc_register(): creates /dev/myled
                 └─ register cleanup action

echo 1 > /dev/myled
  └─ VFS → misc driver → myled_write() → gpiod_set_value_cansleep(gpio, 1)
       └─ GPIO controller driver sets the SoC register → LED on
```

If the module loads *before* the device exists, or the device appears *after* the module, the result is the same: the match happens whenever both sides are present.

## 5. Code walkthrough, in the order things execute

### 5.1 Registration: `module_platform_driver(myled_driver)`

```c
module_platform_driver(myled_driver);
```

A convenience macro that generates the module's `init` and `exit` functions:

```c
static int __init myled_driver_init(void) { return platform_driver_register(&myled_driver); }
module_init(myled_driver_init);
static void __exit myled_driver_exit(void) { platform_driver_unregister(&myled_driver); }
module_exit(myled_driver_exit);
```

Signature: `int platform_driver_register(struct platform_driver *drv);`. It registers the driver with the platform bus so the core can match it against devices.

### 5.2 `struct platform_driver` and `of_device_id`

```c
static const struct of_device_id myled_of_match[] = {
	{ .compatible = "mycompany,myled" },
	{ }                                   /* empty sentinel terminates the table */
};
MODULE_DEVICE_TABLE(of, myled_of_match);
```

- `struct of_device_id` has (among others) a `compatible` string. The match is against the DT node's `compatible` property.
- `MODULE_DEVICE_TABLE(of, ...)` exports the table into the `.ko` metadata, so `depmod` can generate an alias and `udev`/`modprobe` can auto-load the module when a matching DT node appears. That is what `KERNEL_MODULE_AUTOLOAD` is a fallback for.

```c
static struct platform_driver myled_driver = {
	.probe = myled_probe,
	.driver = {
		.name = "myled",
		.of_match_table = myled_of_match,
	},
};
```

`.probe` is the callback the core calls on a match. There's no `.remove` because cleanup is handled by `devm_` (see below).

### 5.3 `myled_probe`

```c
static int myled_probe(struct platform_device *pdev)
```

`pdev` represents the DT node. `&pdev->dev` is the generic `struct device *` used by most kernel APIs.

**a) Allocate driver state**

```c
led = devm_kzalloc(&pdev->dev, sizeof(*led), GFP_KERNEL);
```

`void *devm_kzalloc(struct device *dev, size_t size, gfp_t gfp);`: zero-initialized allocation. The `devm_` prefix means *device-managed*: the memory is tied to `dev` and freed automatically when the driver unbinds or probe fails. `GFP_KERNEL` means "may sleep to get memory", which is fine in probe context.

**b) Get the GPIO from the DT**

```c
led->gpio = devm_gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW);
```

`struct gpio_desc *devm_gpiod_get(struct device *dev, const char *con_id, enum gpiod_flags flags);`

- `con_id = "led"`: the kernel looks for a DT property named `led-gpios` (`<con_id>-gpios`). This is the link between the driver and the overlay.
- Internally it follows the phandle to the GPIO controller, translates `<17 0>` into a line on that chip, and applies the polarity flag.
- `GPIOD_OUT_LOW`: request the line as an **output**, initially logical 0.
- Returns an opaque `struct gpio_desc *` handle, or an error encoded in the pointer.
- The `devm_` version releases the GPIO automatically on unbind.

**c) Error handling**

```c
if (IS_ERR(led->gpio))
	return dev_err_probe(&pdev->dev, PTR_ERR(led->gpio), "cannot get led gpio\n");
```

Kernel pointer-returning functions encode errors as small negative values cast to pointers. `IS_ERR(p)` tests for that and `PTR_ERR(p)` extracts the errno. `int dev_err_probe(struct device *dev, int err, const char *fmt, ...)` logs the message and returns `err`. It's special-cased for `-EPROBE_DEFER` (GPIO controller not ready yet), which it logs quietly and which makes the kernel retry probe later.

**d) Create the user interface**

```c
led->misc.minor  = MISC_DYNAMIC_MINOR;
led->misc.name   = "myled";
led->misc.fops   = &myled_fops;
led->misc.parent = &pdev->dev;
ret = misc_register(&led->misc);
```

A **misc device** is the simplest character device. All misc devices share major number 10, and you only choose a minor. `struct miscdevice` fields used:

- `minor`: `MISC_DYNAMIC_MINOR` asks the kernel to pick one.
- `name`: becomes `/dev/myled` (devtmpfs/udev creates the node).
- `fops`: the table of functions invoked on `read`/`write`/etc.
- `parent`: links it to your platform device in sysfs.
- `mode` (optional): the permissions, which is what we discussed in the previous answer.

`int misc_register(struct miscdevice *misc);` returns 0 or a negative errno.

**e) Automatic unregister**

```c
return devm_add_action_or_reset(&pdev->dev, myled_unregister, &led->misc);
```

`int devm_add_action_or_reset(struct device *dev, void (*action)(void *), void *data);` registers `action(data)` to run when the device is unbound. (If registering the action itself fails, it calls the action immediately, hence "or_reset".) Here that calls `misc_deregister()` on removal, so no `.remove` callback is needed.

### 5.4 `myled_fops` and `container_of`

```c
static const struct file_operations myled_fops = {
	.owner = THIS_MODULE,
	.write = myled_write,
	.read  = myled_read,
};
```

`struct file_operations` is a table of function pointers the VFS calls. `.owner = THIS_MODULE` pins the module in memory while the file is open, so you can't `rmmod` it mid-write.

When a program calls `open("/dev/myled")`, the misc core's open routine stores your `struct miscdevice *` in `file->private_data`. Each later call receives that `struct file *`:

```c
struct miscdevice *m = f->private_data;
struct myled *led = container_of(m, struct myled, misc);
```

`container_of(ptr, type, member)` takes a pointer to a *member* of a struct and returns a pointer to the *enclosing* struct, by subtracting the member's offset. You have the embedded `misc`, and you want the `struct myled` around it, which holds `gpio`. This is the standard kernel way to get per-device state from a generic handle.

### 5.5 `myled_write`

Signature (fixed by `file_operations`): `ssize_t (*write)(struct file *, const char __user *buf, size_t len, loff_t *off);`

```c
if (!len) return 0;
if (copy_from_user(&c, buf, 1)) return -EFAULT;
```

`buf` is a **user-space pointer**. The kernel must never dereference it directly (it may be invalid, swapped out, or malicious). `unsigned long copy_from_user(void *to, const void __user *from, unsigned long n);` safely copies `n` bytes and returns the number of bytes it **failed** to copy, so non-zero means error, and we return `-EFAULT` ("bad address").

```c
case '0': gpiod_set_value_cansleep(led->gpio, 0); break;
case '1': gpiod_set_value_cansleep(led->gpio, 1); break;
default:  return -EINVAL;
```

`void gpiod_set_value_cansleep(struct gpio_desc *desc, int value);` sets the line's **logical** value (the polarity flag from the DT is applied for you, so `1` always means "on"). The `_cansleep` variant is allowed to sleep, which is needed for GPIO controllers behind I2C/SPI and is always safe from process context like this. We only look at the first byte, so `echo 1 > /dev/myled` (which sends `"1\n"`, 2 bytes) works. Returning `len` tells userspace all bytes were consumed; returning less would make `write()` get called again with the remainder.

### 5.6 `myled_read`

```c
char c = gpiod_get_value_cansleep(led->gpio) ? '1' : '0';
if (*off || !len) return 0;
if (copy_to_user(buf, &c, 1)) return -EFAULT;
*off = 1;
return 1;
```

`int gpiod_get_value_cansleep(struct gpio_desc *desc);` reads the logical level. `copy_to_user` is the reverse of `copy_from_user`. The `*off` check is how a read signals EOF: the first `read()` returns 1 byte and sets the file offset to 1, and the next `read()` sees `*off != 0` and returns 0. Without that, `cat /dev/myled` would loop forever.

## 6. Summary of the DT ↔ driver contract

| DT side (overlay) | Driver side (`myled.c`) | Effect |
|---|---|---|
| `compatible = "mycompany,myled"` | `myled_of_match[]` | Kernel binds driver to node, calls `probe` |
| `led-gpios = <&gpio 17 0>` | `devm_gpiod_get(dev, "led", ...)` | Driver gets a handle to GPIO17 with correct polarity |
| node exists under `/` | `platform_device` created automatically | Provides `pdev` to `probe` |

You could extend the contract without changing the driver's structure. For example, add `label = "status";` to the node and read it in probe with `device_property_read_string(&pdev->dev, "label", &name)` to name the device `/dev/status`. The DT supplies configuration, the driver supplies behavior.

If you want, I can next show how to add an `ioctl` or a `timer`-based blink to this driver, or explain how `gpiod_*` ends up writing the actual BCM2835/RP1 registers underneath.
