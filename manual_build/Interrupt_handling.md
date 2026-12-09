# **Next topic: Linux interrupt handling**

Think about a typical embedded system:

- A hardware device generates an interrupt.
- The CPU temporarily stops its current execution.
- The interrupt handler executes.
- The CPU resumes its previous work.

For example, an Ethernet controller receives a packet and generates an interrupt to notify the CPU.

## **1. How Linux handles interrupts**

Linux commonly separates interrupt processing into two parts:

**Hardware interrupt**

Ethernet packet received

**Top half — Hard IRQ handler**

Runs immediately

Acknowledges interrupt, captures essential information, schedules further processing.

**Bottom half — Deferred processing**

Runs later

Processes received data and performs work that should not happen in hard IRQ context.

Why do we separate these two parts?

Because the hard IRQ handler must execute quickly. It cannot perform operations that may sleep, such as waiting for a mutex or performing blocking I/O.

## **2. Different mechanisms for deferred work**

Linux provides several mechanisms:

| Mechanism    | Main purpose                                                                 |
| ------------ | ---------------------------------------------------------------------------- |
| Softirq      | High-performance deferred processing, commonly used by networking            |
| Tasklet      | Simpler deferred processing mechanism; now considered legacy for new designs |
| Workqueue    | Execute deferred work in process context; can sleep                          |
| Threaded IRQ | Run the main interrupt processing in a kernel thread                         |

One important distinction:

- Softirqs and tasklets execute in atomic context and cannot sleep.
- Workqueues execute in process context and can sleep.
- Threaded IRQ handlers also execute in thread context and can sleep.

## **3. Why is this relevant to your character driver?**

Imagine that we eventually connect a physical hardware device to our driver.

The hardware generates an interrupt whenever new data arrives.

Our driver could:

1. Receive the interrupt.
2. Quickly acknowledge it.
3. Schedule a workqueue.
4. Let the workqueue process the received data.
5. Make the data available through `/dev/mydevice`.
6. Wake up any user-space process waiting in `read()`.

This is a common pattern in real Linux device drivers.

## **4. Our practical roadmap**

I'd suggest implementing these steps in order:

1. Understand Linux IRQ registration and `request_irq()`.
2. Write a simple interrupt handler.
3. Understand hard IRQ versus deferred processing.
4. Implement a workqueue.
5. Understand threaded IRQs.
6. Connect interrupt notification with a user-space `read()` operation.


**One important limitation of our current QEMU setup:** We don't have a physical interrupt-generating peripheral connected to a custom driver. We can still learn the Linux APIs and build simulated experiments, but a real hardware IRQ lab will require an appropriate device or virtual hardware.

Let's start with `request_irq()` and understand how Linux registers and invokes an interrupt handler.

Let's do it. We'll learn `request_irq()` using your existing ARM64 Linux 6.6 kernel running in QEMU.

First, an important distinction: **we cannot generate a genuine hardware interrupt simply by calling a C function.** Instead, we'll use QEMU's virtual hardware to understand IRQs, and build a small simulated driver to explore interrupt-handler registration and execution.

We'll start with the Linux IRQ framework, then move to a real virtual interrupt source if one is available in the QEMU machine.

# **1. What is&#x20;**`request_irq()`**?**

In Linux, a device driver uses `request_irq()` to register an interrupt handler with the kernel.

Its simplified function prototype is:

```
int request_irq(
    unsigned int irq,
    irq_handler_t handler,
    unsigned long flags,
    const char *name,
    void *dev
);
```

Let's understand each parameter.

| Parameter | Meaning                                       |
| --------- | --------------------------------------------- |
| `irq`     | Linux IRQ number                              |
| `handler` | Function called when the interrupt occurs     |
| `flags`   | Interrupt configuration flags                 |
| `name`    | Name displayed in `/proc/interrupts`          |
| `dev`     | Device-specific pointer passed to the handler |

The handler has this signature:

```
irqreturn_t my_interrupt_handler(
    int irq,
    void *dev_id
);
```

It returns one of:

- `IRQ_HANDLED`: Your driver handled the interrupt.
- `IRQ_NONE`: The interrupt did not originate from your device or was not handled.

A simplified example:

```
static irqreturn_t my_interrupt_handler(int irq, void *dev_id)
{
    pr_info("Interrupt received! IRQ=%d\n", irq);

    return IRQ_HANDLED;
}
```

# **2. How does the interrupt reach your driver?**

Your ARM64 QEMU machine uses a virtual ARM Generic Interrupt Controller (GIC).

The general flow is:

**Virtual device**

Generates an interrupt

**GIC — Generic Interrupt Controller**

Identifies and routes the interrupt to a CPU

**ARM64 Linux IRQ subsystem**

Maps the hardware interrupt to a Linux IRQ

**Your registered interrupt handler**

Called by the kernel's IRQ handling path

Notice something important: the IRQ number passed to `request_irq()` is a Linux IRQ number, not necessarily the hardware interrupt number used by the GIC.

The kernel's IRQ domain maps hardware interrupt identifiers to Linux IRQ numbers.

# **3. First inspect the interrupts in your QEMU system**

Before writing a driver, let's see what interrupts Linux already knows about.

Boot QEMU and execute:

```
cat /proc/interrupts
```

You should see output containing entries similar to:

```
           CPU0       CPU1
  1:          ...        ...   GICv3   ...
  2:          ...        ...   GICv3   ...
```

The exact output depends on your QEMU configuration and kernel.

Each row represents an IRQ known to Linux. The columns show how many times that IRQ has been handled on each CPU.

Also inspect the kernel configuration:

```
zcat /proc/config.gz | grep -E 'CONFIG_IRQ_SIM|CONFIG_GPIOLIB'
```

If `/proc/config.gz` is unavailable, run this on your Ubuntu host:

```
grep -E 'CONFIG_IRQ_SIM|CONFIG_GPIOLIB' \
    ~/embedded-linux-project/kernel/linux-6.6/.config
```

We're particularly interested in `CONFIG_IRQ_SIM`, which enables Linux's IRQ simulator.

# **4. Why can't we just choose an IRQ number?**

Suppose you write:

```
request_irq(5, my_interrupt_handler, 0, "mydevice", NULL);
```

This does not mean Linux will generate an interrupt for you.

IRQ 5 must correspond to a valid IRQ that your driver is entitled to use. It may already belong to another device, or it may not exist.

In a real device driver, you normally obtain the IRQ from the platform device's Device Tree resource:

```
int irq;

irq = platform_get_irq(pdev, 0);
if (irq < 0)
    return irq;

ret = request_irq(irq,
                  my_interrupt_handler,
                  0,
                  "mydevice",
                  mydevice);
```

We'll explore platform drivers and Device Tree later.

# **5. Our planned simulation**

If IRQ simulation is enabled, we'll create a driver using the Linux IRQ simulator:

1. Create a simulated interrupt.
2. Register an interrupt handler.
3. Trigger the simulated interrupt.
4. Observe the handler being executed.
5. Release the IRQ when unloading the module.

This lets us learn the actual IRQ registration and handling path without physical hardware.

**Your first checkpoint:** Please send me the output of these two commands:

```
cat /proc/interrupts
```

And:

```
grep -E 'CONFIG_IRQ_SIM|CONFIG_GPIOLIB' \
    ~/embedded-linux-project/kernel/linux-6.6/.config
```

Then we'll choose the appropriate simulation method for your existing kernel rather than assuming an IRQ number or hardware source.

Excellent. Your output confirms that QEMU is exposing several virtual devices and that Linux is handling their interrupts.

More importantly, you have a virtual GPIO controller:

```
21: 0 0 9030000.pl061 3 Edge GPIO Key Poweroff
```

This is the **PL061 GPIO controller**, a virtual GPIO device provided by the QEMU `virt` machine.

You also have:

- `arch_timer`: ARM generic timer interrupt.
- `uart-pl011`: virtual UART interrupt.
- `virtio`: virtual device interrupts.
- `pl031`: virtual real-time clock interrupt.
- `pl061`: virtual GPIO interrupt.

This is useful because we have a real virtual hardware environment, not just a software mock.

One correction: your output doesn't show `CONFIG_IRQ_SIM`, so we shouldn't assume the IRQ simulator is enabled. We can investigate it, but I suggest using the virtual GPIO controller as our eventual interrupt source.

## **1. Understand your interrupt output**

Let's interpret one entry:

```
13: 127 0 GIC-0 33 Level uart-pl011
```

| Field        | Meaning                    |
| ------------ | -------------------------- |
| `13`         | Linux IRQ number           |
| `127`        | Interrupt count on CPU0    |
| `0`          | Interrupt count on CPU1    |
| `GIC-0`      | Interrupt controller       |
| `33`         | Hardware interrupt number  |
| `Level`      | Level-triggered interrupt  |
| `uart-pl011` | Device using the interrupt |

Notice that Linux IRQ 13 and hardware IRQ 33 are different numbers.

Also, don't try to register a handler on IRQ 21. It is already being used by the GPIO poweroff driver.

## **2. Check which simulation facilities your kernel supports**

On your Ubuntu host, run:

```
cd ~/embedded-linux-project/kernel/linux-6.6

grep -E 'CONFIG_(IRQ_SIM|GPIO_SIM|GPIOLIB|DEBUG_FS)' .config
```

I'm particularly interested in:

- `CONFIG_IRQ_SIM`: support for simulated IRQ domains.
- `CONFIG_GPIO_SIM`: software GPIO controller simulation.
- `CONFIG_DEBUG_FS`: kernel debugging interface.

If these options are disabled, we can enable the appropriate one and rebuild the kernel.

## **3. Inspect the virtual GPIO controller**

Inside QEMU, run:

```
ls -l /sys/bus/platform/devices/9030000.pl061
```

Then:

```
ls -l /sys/bus/platform/devices/9030000.pl061/driver
```

This helps us identify which Linux driver owns the virtual GPIO controller.

**What I want to achieve in this lab**

Target experiment

**Simulated GPIO interrupt**

1. Configure a simulated GPIO input.
2. Register an interrupt handler using `request_irq()`.
3. Change the simulated GPIO input state.
4. Observe the interrupt handler executing.
5. Release the IRQ using `free_irq()`.

This will be much closer to writing a real GPIO-based Linux device driver than simply calling an interrupt-handler function manually.

Perfect! We found it. And this reveals an interesting detail about the Linux device model.

Your GPIO controller is registered on the **AMBA bus**, not the platform bus.

You found:

```
/sys/devices/platform/9030000.pl061
/sys/bus/amba/devices/9030000.pl061
/sys/bus/amba/drivers/pl061_gpio/9030000.pl061
```

The third path is particularly interesting:

```
/sys/bus/amba/drivers/pl061_gpio/9030000.pl061
```

It tells us that the Linux `pl061_gpio` driver is bound to this device.

## **1. Understand the directory structure**

| Path                                | Meaning                                              |
| ----------------------------------- | ---------------------------------------------------- |
| `/sys/devices/platform/`            | Device hierarchy containing platform-related devices |
| `/sys/bus/amba/devices/`            | Devices registered on the AMBA bus                   |
| `/sys/bus/amba/drivers/pl061_gpio/` | Driver managing PL061 GPIO devices                   |

The sysfs hierarchy can expose a device through more than one path. These paths may be links into the same underlying device object.

## **2. Let's inspect the GPIO controller**

Inside QEMU, execute:

```
ls -l /sys/devices/platform/9030000.pl061/
```

Then:

```
cat /sys/devices/platform/9030000.pl061/uevent
```

Also inspect the GPIO chip information:

```
ls -l /sys/bus/gpio/devices/
```

If that directory exists, you should find something similar to:

```
gpiochip0
```

Check whether the GPIO character device interface is available:

```
ls -l /dev/gpiochip*
```

If it exists, we may be able to use the GPIO character-device interface to manipulate virtual GPIO lines.

## **3. Our next step**

I want to use the PL061 controller as our virtual hardware interrupt source.

The experiment will look like this:

**QEMU virtual GPIO input**

**PL061 GPIO controller**

**Linux GPIO IRQ handler**

Registered through request_irq()

One important distinction: finding the GPIO controller doesn't mean we can arbitrarily trigger its interrupt. We need an actual GPIO input transition, and QEMU must provide a way to stimulate that input.

Excellent! Everything is working as expected. We have successfully identified the virtual GPIO controller and confirmed that the Linux PL061 driver is managing it.

Let's examine what we have discovered.

# **1. Understanding the PL061 device**

Your output contains:

```
DRIVER=pl061_gpio
OF_NAME=pl061
OF_FULLNAME=/pl061@9030000
OF_COMPATIBLE_0=arm,pl061
AMBA_ID=00041061
```

This tells us:

| Property     | Meaning                          |
| ------------ | -------------------------------- |
| `pl061_gpio` | Linux driver bound to the device |
| `arm,pl061`  | Device Tree compatible string    |
| `9030000`    | Device's MMIO base address       |
| `00041061`   | AMBA peripheral identification   |

You also have:

```
gpiochip0
```

This means Linux has registered the PL061 controller with the GPIO subsystem.

The PL061 provides **8 GPIO lines**.

# **2. Let's inspect its GPIO lines**

Inside QEMU, execute:

```
ls -l /sys/devices/platform/9030000.pl061/gpiochip0/
```

Then:

```
cat /sys/devices/platform/9030000.pl061/gpiochip0/base
cat /sys/devices/platform/9030000.pl061/gpiochip0/ngpio
cat /sys/devices/platform/9030000.pl061/gpiochip0/label
```

The `ngpio` value should be 8.

These attributes tell us:

- `base`: First GPIO number assigned by the legacy GPIO numbering interface.
- `ngpio`: Number of GPIO lines.
- `label`: Name of the GPIO controller.

# **3. How can we generate an interrupt?**

We need to understand one important thing about our virtual hardware.

The PL061 controller can generate interrupts when a GPIO input changes state. However, changing a GPIO line's direction or value from Linux is not necessarily equivalent to physically changing an external input pin.

For example, configuring a GPIO as output and writing `1` does not automatically simulate an external input transition.

We need a way to stimulate the virtual GPIO input from outside the controller.

There are two possible approaches:

**Approach A — QEMU virtual GPIO**

Use a QEMU-supported GPIO connection or virtual peripheral to change an input line. This is closer to real hardware.

**Approach B — Linux IRQ simulator**

Use Linux's IRQ simulation framework to generate software-triggered interrupts. This is easier for learning `request_irq()`, although it does not simulate the electrical GPIO behavior.

For our learning project, I recommend starting with B to understand IRQ registration and handling, then returning to the PL061 controller.

# **4. One more kernel configuration check**

On your Ubuntu host, execute:

```
grep -E 'CONFIG_(IRQ_SIM|GPIO_SIM|GPIOLIB|DEBUG_FS)' \
    ~/embedded-linux-project/kernel/linux-6.6/.config
```

We already know `GPIOLIB=y`. Now we need to determine whether `IRQ_SIM` or `GPIO_SIM` is available in your configuration.

That's fine. You're not doing anything wrong. The difference comes from the **Linux GPIO sysfs interface and kernel version/configuration**.

Your output shows that `gpiochip0` is registered as a device on the GPIO bus:

```
/sys/devices/platform/9030000.pl061/gpiochip0
```

But the attributes I mentioned (`base`, `ngpio`, `label`) are not guaranteed to appear in that directory. My earlier instructions were too specific about their location.

Let's inspect the GPIO subsystem more accurately.

## **1. Check whether the GPIO character-device interface exists**

Inside QEMU:

```
ls -l /dev/gpio*
```

Also:

```
cat /sys/devices/platform/9030000.pl061/gpiochip0/dev
```

The second command should show a major and minor device number, for example:

```
254:0
```

If `/dev/gpiochip0` exists, we can use the modern GPIO character-device interface.

## **2. Check the GPIO kernel configuration**

On your Ubuntu host:

```
grep -E 'CONFIG_(GPIO_CDEV|GPIO_SYSFS|GPIO_SIM|IRQ_SIM)' \
    ~/embedded-linux-project/kernel/linux-6.6/.config
```

These options have different purposes:

| Configuration       | Purpose                         |
| ------------------- | ------------------------------- |
| `CONFIG_GPIO_CDEV`  | GPIO character-device interface |
| `CONFIG_GPIO_SYSFS` | Legacy GPIO sysfs interface     |
| `CONFIG_GPIO_SIM`   | Simulated GPIO controller       |
| `CONFIG_IRQ_SIM`    | Simulated interrupt controller  |

## **3. An important distinction**

I want to clarify our learning approach.

The PL061 controller is real virtual hardware provided by QEMU. Its GPIO lines can generate interrupts, but we need a way to stimulate an input line.

The IRQ simulator is a different mechanism: it allows us to generate simulated interrupts through Linux's IRQ infrastructure.

For learning `request_irq()`, the IRQ simulator is probably the simplest starting point. We can then return to PL061 and understand how a real GPIO driver obtains and registers its IRQ.

Thanks. This tells us that your kernel has the GPIO character-device interface enabled, but **GPIO Simulator is disabled**:

```
CONFIG_GPIO_CDEV=y
CONFIG_GPIO_CDEV_V1=y
# CONFIG_GPIO_SIM is not set
```

For our interrupt-handling lab, enabling `CONFIG_GPIO_SIM` is one possible route. It provides a virtual GPIO controller that we can use to experiment without physical hardware.

### **Step 1: Check whether IRQ Simulator is available**

From your Ubuntu host, run:

```
grep -E 'CONFIG_(IRQ_SIM|GPIO_SIM)' \
    ~/embedded-linux-project/kernel/linux-6.6/.config
```

Also check whether the source files exist:

```
ls ~/embedded-linux-project/kernel/linux-6.6/drivers/irqchip/irq-sim.c
ls ~/embedded-linux-project/kernel/linux-6.6/drivers/gpio/gpio-sim.c
```

### **Step 2: Why we're checking this**

There are two related but different mechanisms:

- **GPIO Simulator (**`CONFIG_GPIO_SIM`**)**: creates virtual GPIO lines. We can use these to learn GPIO input/output and edge-triggered events.
- **IRQ Simulator (**`CONFIG_IRQ_SIM`**)**: creates simulated interrupt sources. This is closer to our goal of learning `request_irq()`.

Good observation. This means your Linux 6.6 source contains the GPIO simulator, but apparently does not contain a standalone `irq-sim.c` implementation at the expected location.

Let's use **GPIO Simulator** instead. It is a good fit for our QEMU-only learning environment.

The idea is:

1. Create a virtual GPIO chip using `gpio-sim`.
2. Configure one of its GPIO lines as an input.
3. Generate an input transition.
4. Have a kernel driver receive the corresponding interrupt through `request_irq()`.

One important distinction: GPIO Simulator provides simulated GPIO lines, but we still need to establish how its interrupt support is exposed before writing the driver.

### **Step 1: Enable GPIO Simulator**

On your Ubuntu host:

```
cd ~/embedded-linux-project/kernel/linux-6.6

make menuconfig
```

Navigate to:

```
Device Drivers
  --- GPIO Support
      <*> GPIO Simulator
```

Save the configuration and verify:

```
grep CONFIG_GPIO_SIM .config
```

Expected:

```
CONFIG_GPIO_SIM=y
```

For now, don't rebuild the kernel yet.

### **Step 2: Inspect the simulator implementation**

Please run:

```
grep -nE 'irq|interrupt|module_init|configfs|gpio_sim' \
    drivers/gpio/gpio-sim.c
```

Also run:

```
grep -n -A20 -B5 'config GPIO_SIM' drivers/gpio/Kconfig
```

Excellent! This reveals an important detail in your Linux 6.6 source:

```
config GPIO_SIM
    tristate "GPIO Simulator Module"
    select IRQ_SIM
    select CONFIGFS_FS
```

**Enabling&#x20;**`GPIO_SIM`**&#x20;automatically selects&#x20;**`IRQ_SIM`**.**

So you don't need to find a separate `irq-sim.c` file at the path we checked. My earlier assumption that it would be located in `drivers/irqchip/irq-sim.c` was too specific.

The GPIO simulator depends on the IRQ simulator internally. This is exactly what we need for our experiment.

### **Step 1: Enable the simulator**

Run:

```
cd ~/embedded-linux-project/kernel/linux-6.6
make menuconfig
```

Navigate to:

```
Device Drivers
  → GPIO Support
      → GPIO Simulator Module
```

I suggest selecting `M` (module) initially. This lets us load and unload the simulator independently.

After saving, check:

```
grep -E 'CONFIG_(GPIO_SIM|IRQ_SIM|CONFIGFS_FS)' .config
```

You should see `CONFIG_GPIO_SIM=m`, with IRQ simulator and configfs support enabled.

### **Step 2: Find the IRQ simulator implementation**

Let's locate its actual source in your kernel tree:

```
find . -iname '*irq*sim*'
```

And inspect the GPIO simulator's IRQ-related code:

```
grep -nE 'irq|interrupt|irq_sim' drivers/gpio/gpio-sim.c
```

### **Step 3: Check the GPIO simulator documentation**

```
ls Documentation/admin-guide/gpio/
```

Look for `gpio-sim.rst`.

Perfect! We've found the actual implementation. Your Linux 6.6 source has the IRQ simulator in:

```
kernel/irq/irq_sim.c
include/linux/irq_sim.h
```

And your `gpio-sim.c` output confirms that it uses the IRQ simulator internally.

There are two particularly important pieces of code:

```
static int gpio_sim_to_irq(struct gpio_chip *gc, unsigned int offset)
{
    return irq_create_mapping(chip->irq_sim, offset);
}
```

This maps a GPIO line to a Linux IRQ number.

And:

```
ret = irq_set_irqchip_state(irq, IRQCHIP_STATE_PENDING,
                            true);
```

This marks the simulated interrupt as pending when the GPIO input changes and the configured edge condition matches.

**This is the mechanism we'll use:** changing a simulated GPIO input can generate an IRQ through the Linux IRQ subsystem, without physical hardware.

### **Next: Enable and build the simulator**

First, enable `GPIO_SIM` as a module:

```
cd ~/embedded-linux-project/kernel/linux-6.6
make menuconfig
```

Select:

```
Device Drivers
  → GPIO Support
      → GPIO Simulator Module
```

Choose `M`, save, and verify:

```
grep -E 'CONFIG_(GPIO_SIM|IRQ_SIM|CONFIGFS_FS)' .config
```

Then build the kernel and modules:

```
make -j$(nproc) Image modules
```

Check that the GPIO simulator module was generated:

```
find . -name 'gpio-sim.ko'
```

### **What we'll do after building**

Our experiment will have three parts:

1. Load `gpio-sim.ko` and mount configfs inside QEMU.
2. Create a simulated GPIO chip with two lines and configure one line for input.
3. Write a small kernel module that obtains the GPIO's IRQ using `gpiod_to_irq()` and registers its handler using `request_irq()`.

We'll then change the simulated input and observe the interrupt handler being called.

One important detail: the simulated GPIO's IRQ is generated through `irq_sim`; we won't manually invoke our interrupt handler. That lets us exercise the actual Linux IRQ handling path.


Excellent! Now we have the GPIO simulator module built. Let's move to the QEMU environment and create our first virtual GPIO controller.

We'll do this in small steps.

## **Step 1: Copy the new kernel and modules**

First, on your Ubuntu host, copy the newly built kernel image:

```
cp ~/embedded-linux-project/kernel/linux-6.6/arch/arm64/boot/Image \
   ~/embedded-linux-project/images/Image
```

We also need the simulator module and its dependency, `irq_sim`.

Check which modules were generated:

```
cd ~/embedded-linux-project/kernel/linux-6.6

find . -name '*sim*.ko'
```

You should find `gpio-sim.ko`. The IRQ simulator may be built into the kernel rather than as a separate module.

## **Step 2: Boot QEMU with the new kernel**

Use your existing QEMU command, but point it to the updated image:

```
qemu-system-aarch64 \
    -machine virt \
    -cpu cortex-a57 \
    -m 1024 \
    -smp 2 \
    -nographic \
    -kernel images/Image \
    -initrd images/rootfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init"
```

## **Step 3: Copy the module into the root filesystem**

On your host, create a directory for kernel modules:

```
mkdir -p ~/embedded-linux-project/rootfs/lib/modules/6.6.0
```

Copy the module:

```
cp ~/embedded-linux-project/kernel/linux-6.6/drivers/gpio/gpio-sim.ko \
   ~/embedded-linux-project/rootfs/lib/modules/6.6.0/
```

Regenerate the initramfs:

```
cd ~/embedded-linux-project/rootfs

sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

Reboot QEMU with the updated initramfs.

## **Step 4: Load the module inside QEMU**

Inside the QEMU shell:

```
insmod /lib/modules/6.6.0/gpio-sim.ko
```

Check:

```
lsmod
dmesg | tail
```

Also check configfs:

```
mount -t configfs none /sys/kernel/config
```

That's perfectly normal! It doesn't necessarily indicate a problem.

The `gpio-sim` module may not print anything to `dmesg` when it is loaded successfully. It registers a driver that waits for us to create a simulated GPIO device.

In other words, **loading the module does not automatically create a GPIO chip.** We need to create one through `configfs`.

## **Step 1: Verify that the module is loaded**

Inside QEMU:

```
lsmod
```

You should see something similar to:

```
gpio_sim    ...
```

Also check:

```
ls /sys/module/gpio_sim
```

## **Step 2: Mount configfs**

Run:

```
mount -t configfs none /sys/kernel/config
```

Verify:

```
ls /sys/kernel/config
```

You should see a directory named:

```
gpio-sim
```

If it isn't present, check:

```
ls /sys/kernel/config/
dmesg | tail -30
```

## **Step 3: Inspect the GPIO simulator configuration interface**

Run:

```
ls -R /sys/kernel/config/gpio-sim
```

We should now be able to configure a simulated GPIO chip.

Great! Everything is working as expected.

We can confirm:

- `gpio_sim` is loaded as a kernel module.
- `initstate` is available under `/sys/module/gpio_sim`.
- `gpio-sim` is registered in configfs.
- Configfs is mounted successfully.

Now let's create our first virtual GPIO controller.

## **Step 1: Create a GPIO simulator instance**

Inside QEMU, execute:

```
cd /sys/kernel/config/gpio-sim

mkdir gpio-bank0
```

Check:

```
ls gpio-bank0
```

You should see configuration directories such as `gpio-bank` and `live`.

## **Step 2: Configure the GPIO bank**

Run:

```
cd gpio-bank0
mkdir gpio-bank0
```

Configure the number of GPIO lines:

```
echo 2 > gpio-bank0/num_lines
```

Set a label:

```
echo "my-virtual-gpio" > gpio-bank0/label
```

Check:

```
cat gpio-bank0/num_lines
cat gpio-bank0/label
```

We are creating two virtual GPIO lines:

- GPIO line 0: input, which we'll use to generate interrupts.
- GPIO line 1: available for further experiments.

## **Step 3: Activate the virtual GPIO controller**

From `/sys/kernel/config/gpio-sim/gpio-bank0`, run:

```
echo 1 > live
```

This activates the simulated GPIO chip.

Check the kernel messages:

```
dmesg | tail -20
```

And inspect the registered GPIO chips:

```
ls -l /sys/bus/gpio/devices/
```

You should see a new GPIO chip.

Excellent! We have successfully created our first simulated GPIO controller in QEMU.

Your output shows two GPIO chips:

```
gpiochip0 -> .../9030000.pl061/gpiochip0
gpiochip1 -> .../gpio-sim.0/gpiochip1
```

- `gpiochip0` is the existing QEMU PL061 hardware simulator.
- `gpiochip1` is our newly created virtual GPIO controller.

GPIO simulator working

## **Step 1: Inspect the new GPIO chip**

Inside QEMU, run:

```
cat /sys/bus/gpio/devices/gpiochip1/label
cat /sys/bus/gpio/devices/gpiochip1/ngpio
cat /sys/bus/gpio/devices/gpiochip1/base
```

Depending on your kernel configuration, some of these sysfs attributes might not exist. That's okay.

Also inspect the device:

```
ls -l /sys/bus/gpio/devices/gpiochip1/
```

## **Step 2: Understand what we have created**

Our virtual GPIO controller has two lines:

| GPIO line | Purpose                   |
| --------- | ------------------------- |
| Line 0    | Simulated interrupt input |
| Line 1    | Available for experiments |

The GPIO simulator internally creates an IRQ domain. When a GPIO input changes, it can generate a corresponding Linux interrupt.

The flow will be:

```
Change simulated GPIO input
          |
          v
     GPIO Simulator
          |
          v
      IRQ Simulator
          |
          v
    Linux IRQ subsystem
          |
          v
      request_irq()
          |
          v
   Our interrupt handler
```

## **Step 3: Next, we will write a kernel driver**

Before writing it, I want to verify the GPIO chip's actual configuration and IRQ mapping.

Please share the output of:

```
ls -l /sys/bus/gpio/devices/gpiochip1/
```

Then we'll write a small platform-independent kernel module that obtains the simulated GPIO line and registers its IRQ handler.

One important detail: we'll use the GPIO descriptor API (`gpiod_to_irq()`), rather than hardcoding an IRQ number. This is how a real Linux GPIO-consuming driver should work.

Perfect! This output tells us that your simulated GPIO chip exposes two GPIO lines:

```
gpiochip1/
├── sim_gpio0
├── sim_gpio1
├── dev
├── driver
├── power
├── subsystem
├── software_node
└── uevent
```

The two entries `sim_gpio0` and `sim_gpio1` correspond to the two GPIO lines we configured.

Now let's inspect how the simulator exposes the controls for these lines.

## **Step 1: Inspect GPIO line attributes**

Inside QEMU, run:

```
ls -l /sys/bus/gpio/devices/gpiochip1/sim_gpio0
ls -l /sys/bus/gpio/devices/gpiochip1/sim_gpio1
```

Also inspect the simulator's configfs directory:

```
ls -l /sys/kernel/config/gpio-sim/gpio-bank0/gpio-bank0
```

## **Step 2: Check GPIO character devices**

Run:

```
ls -l /dev/gpio*
```

We will use the GPIO character-device interface to manipulate the virtual input line.

**Why are we doing this?**

Our goal is to make a GPIO input transition from 0 to 1. The simulator should then generate an IRQ, which our kernel driver will receive through `request_irq()`.

Once we know the available controls, we'll write the driver and a small user-space test program.

Great! Now we have identified how to control the simulated GPIO inputs.

Your GPIO simulator exposes two important attributes for each line:

```
sim_gpio0/
    pull
    value

sim_gpio1/
    pull
    value
```

The `value` attribute represents the simulated GPIO input level, while `pull` controls its simulated pull configuration.

We can use this to generate an interrupt.


## **Step 2: Understand the interrupt configuration**

Our kernel driver will perform these operations:

1. Obtain GPIO line 0 using `gpiod_get()`.
2. Convert the GPIO descriptor to a Linux IRQ using `gpiod_to_irq()`.
3. Configure the IRQ for rising-edge detection.
4. Register our handler using `request_irq()`.

The important code will look like this:

```
irq = gpiod_to_irq(gpio);

ret = request_irq(irq,
                  my_irq_handler,
                  IRQF_TRIGGER_RISING,
                  "my_gpio_irq",
                  NULL);
```

And our handler:

```
static irqreturn_t my_irq_handler(int irq, void *dev_id)
{
    pr_info("My GPIO interrupt received! IRQ=%d\n", irq);

    return IRQ_HANDLED;
}
```


## **1. The important distinction:&#x20;**`pull`**&#x20;versus&#x20;**`value`

Your output shows:

```
pull-down
```

The simulator exposes `pull` as a sysfs attribute. It is this attribute that we should use to change the simulated input level.

Try inside QEMU:

```
cd /sys/bus/gpio/devices/gpiochip1/sim_gpio0

echo pull-up > pull
cat value
cat pull
```

Then try:

```
echo pull-down > pull
cat value
cat pull
```

Expected behavior:

| Operation               | Simulated input |
| ----------------------- | --------------- |
| `echo pull-down > pull` | Low (0)         |
| `echo pull-up > pull`   | High (1)        |

The `value` attribute is read-only for this purpose; writing to it is not the correct interface.

## **2. How the interrupt will work**

Once our driver requests the GPIO and registers its IRQ, changing `pull` will cause the simulator to evaluate the configured interrupt edge.

For example:

```
Initial state: pull-down (0)
        |
        v
Driver registers rising-edge IRQ
        |
        v
echo pull-up > pull
        |
        v
GPIO Simulator sets IRQ pending
        |
        v
Linux IRQ subsystem
        |
        v
my_irq_handler()
```

**Try the two&#x20;**`echo`**&#x20;commands first and tell me whether&#x20;**`value`**&#x20;changes between 0 and 1.** Then we'll write the driver using `gpiod_to_irq()` and `request_irq()`.


Great! Now we're ready for the actual interrupt-handling experiment.

We'll write a Linux kernel module that:

1. Obtains GPIO line 0 from our simulated GPIO controller.
2. Converts that GPIO descriptor into a Linux IRQ using `gpiod_to_irq()`.
3. Registers an interrupt handler using `request_irq()`.
4. Prints a message whenever the simulated input changes from low to high.

We'll use the **GPIO descriptor API**, which is the recommended approach for GPIO-consuming Linux drivers.

## **1. Create the kernel module**

On your Ubuntu host, create a directory:

```
mkdir -p ~/embedded-linux-project/drivers/gpio_irq_demo
cd ~/embedded-linux-project/drivers/gpio_irq_demo
```

Create `gpio_irq_demo.c`:

```

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/interrupt.h>
#include <linux/err.h>

#define DRIVER_NAME "gpio-irq-demo"

/* GPIO descriptor and Linux IRQ */
static struct gpio_desc *irq_gpio;
static int irq_number;
static struct platform_device *gpio_pdev;

/* Interrupt handler */
static irqreturn_t my_irq_handler(int irq, void *dev_id)
{
    pr_info("GPIO IRQ received! Linux IRQ number = %d\n", irq);

    return IRQ_HANDLED;
}

/*
 * Map the consumer named gpio-irq-demo to
 * GPIO line 0 of our simulated GPIO controller.
 */
static struct gpiod_lookup_table gpio_lookup = {
    .dev_id = DRIVER_NAME,
    .table = {
        GPIO_LOOKUP("my-virtual-gpio", 0, "irq", GPIO_ACTIVE_HIGH),
        { }
    },
};

static int __init gpio_irq_demo_init(void)
{
    int ret;

    pr_info("GPIO IRQ demo: initializing\n");

    /* Register the GPIO lookup table */
    gpiod_add_lookup_table(&gpio_lookup);

    /* Create a platform device to act as our GPIO consumer */
    gpio_pdev = platform_device_register_simple(
        DRIVER_NAME, -1, NULL, 0);

    if (IS_ERR(gpio_pdev)) {
        ret = PTR_ERR(gpio_pdev);
        gpio_pdev = NULL;
        goto err_lookup;
    }

    /* Obtain GPIO line 0 as an input */
    irq_gpio = gpiod_get(&gpio_pdev->dev, "irq", GPIOD_IN);

    if (IS_ERR(irq_gpio)) {
        ret = PTR_ERR(irq_gpio);
        irq_gpio = NULL;
        goto err_device;
    }

    /* Convert GPIO descriptor to Linux IRQ */
    irq_number = gpiod_to_irq(irq_gpio);

    if (irq_number < 0) {
        ret = irq_number;
        goto err_gpio;
    }

    pr_info("GPIO IRQ demo: mapped GPIO to IRQ %d\n", irq_number);

    /* Register a rising-edge interrupt handler */
    ret = request_irq(irq_number,
                      my_irq_handler,
                      IRQF_TRIGGER_RISING,
                      DRIVER_NAME,
                      gpio_pdev);

    if (ret) {
        pr_err("GPIO IRQ demo: request_irq failed: %d\n", ret);
        goto err_gpio;
    }

    pr_info("GPIO IRQ demo: interrupt registered successfully\n");

    return 0;

err_gpio:
    gpiod_put(irq_gpio);
    irq_gpio = NULL;

err_device:
    platform_device_unregister(gpio_pdev);
    gpio_pdev = NULL;

err_lookup:
    gpiod_remove_lookup_table(&gpio_lookup);
    return ret;
}

static void __exit gpio_irq_demo_exit(void)
{
    free_irq(irq_number, gpio_pdev);

    gpiod_put(irq_gpio);

    platform_device_unregister(gpio_pdev);

    gpiod_remove_lookup_table(&gpio_lookup);

    pr_info("GPIO IRQ demo: module unloaded\n");
}

module_init(gpio_irq_demo_init);
module_exit(gpio_irq_demo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Lab");
MODULE_DESCRIPTION("GPIO simulator interrupt demonstration");

```

## **2. Create the Makefile**

In the same directory, create a file named `Makefile`:

```
obj-m += gpio_irq_demo.o

KDIR := $(HOME)/embedded-linux-project/kernel/linux-6.6

ARCH := arm64
CROSS_COMPILE := aarch64-linux-gnu-

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
```

Make sure the indentation before `$(MAKE)` is a tab.

## **3. Important: Verify the GPIO chip label**

Our lookup table uses:

```
GPIO_LOOKUP("my-virtual-gpio", 0, "irq", GPIO_ACTIVE_HIGH)
```

The first argument must match the actual GPIO chip label, not necessarily its device name.

Check inside QEMU:

```
cat /sys/kernel/config/gpio-sim/gpio-bank0/gpio-bank0/label
```

If the result is different from `my-virtual-gpio`, change the string in the C code accordingly.

## **4. Compile the driver**

On your Ubuntu host:

```
cd ~/embedded-linux-project/drivers/gpio_irq_demo

make
```

You should get:

```
gpio_irq_demo.ko
```

Copy it into your root filesystem:

```
cp gpio_irq_demo.ko \
   ~/embedded-linux-project/rootfs/root/
```

Regenerate your initramfs:

```
cd ~/embedded-linux-project/rootfs

sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

Reboot QEMU.

## **5. Test the interrupt**

Inside QEMU, load the module:

```
insmod /root/gpio_irq_demo.ko
```

Check the kernel messages:

```
dmesg | tail -20
```

Expected messages:

```
GPIO IRQ demo: initializing
GPIO IRQ demo: mapped GPIO to IRQ XX
GPIO IRQ demo: interrupt registered successfully
```

Now generate a rising edge:

```
echo pull-down > /sys/bus/gpio/devices/gpiochip1/sim_gpio0/pull

echo pull-up > /sys/bus/gpio/devices/gpiochip1/sim_gpio0/pull
```

Check:

```
dmesg | tail
```

Expected interrupt

```
GPIO IRQ received! Linux IRQ number = XX
```

You can generate another rising edge by repeating the low-to-high transition.

To unload the driver:

```
rmmod gpio_irq_demo
```

## **6. Understand what we have implemented**

The most important part of this experiment is the relationship between these three APIs:

| API              | Purpose                              |
| ---------------- | ------------------------------------ |
| `gpiod_get()`    | Obtain a GPIO descriptor             |
| `gpiod_to_irq()` | Convert GPIO descriptor to Linux IRQ |
| `request_irq()`  | Register an interrupt handler        |

This is a simplified version of what happens in a real Linux GPIO-consuming device driver.

**Let's first compile this module.** If compilation fails, share the compiler output. We'll fix that before moving to QEMU and testing the interrupt.


Excellent! Congratulations — you've successfully implemented and tested interrupt handling in Linux without any physical hardware.

You have now completed a very useful practical Linux driver exercise.

## **What you have achieved**

Lab completed

Your experiment demonstrated the complete interrupt path:

**Userspace**

`echo pull-up > .../sim_gpio0/pull`

**GPIO Simulator**

Detects the rising edge

**IRQ Simulator**

Marks the simulated IRQ pending

**Linux IRQ subsystem**

Dispatches the interrupt

**Your kernel module**

`my_irq_handler()` executes

## **Important concepts you have learned**

1. `request_irq()` — registering an interrupt handler.
2. `IRQF_TRIGGER_RISING` — configuring edge-triggered interrupts.
3. `gpiod_get()` — obtaining a GPIO descriptor.
4. `gpiod_to_irq()` — mapping a GPIO line to a Linux IRQ.
5. `free_irq()` — releasing an interrupt handler.
6. IRQ domains — mapping hardware or simulated interrupt sources to Linux IRQ numbers.


**before we move i  have question about gpio and irq simulator. When i create a new gpio_bank0 folder and write 1 in the "live" file, it creates a new gpiochip1. why is that?**

Good question! This is actually an important concept in Linux GPIO architecture.

When you create a `gpio_bank0` directory and write `1` into the `live` file, you're asking the **GPIO Simulator driver to instantiate a new GPIO controller**.

Let's understand what happens internally.

## **1. What is a GPIO chip in Linux?**

In Linux, a GPIO controller is represented by a `struct gpio_chip`.

A GPIO controller can be:

- A physical GPIO peripheral inside an SoC.
- An external GPIO controller connected over I2C or SPI.
- A virtual GPIO controller, such as our GPIO simulator.

For example, your QEMU system already has:

```
gpiochip0 -> 9030000.pl061
```

This is the PL061 GPIO controller provided by the QEMU virtual machine.

When we create our simulator, Linux registers another GPIO controller:

```
gpiochip1 -> gpio-sim.0
```

The number `1` is assigned because `gpiochip0` is already registered.

## **2. What happens when you write&#x20;**`1`**&#x20;to&#x20;**`live`**?**

Let's follow the internal implementation.

Your configfs structure looks like this:

```
/sys/kernel/config/gpio-sim/
    |
    +-- gpio-bank0/
          |
          +-- live
          |
          +-- gpio-bank0/
                |
                +-- num_lines
                +-- label
```

When you execute:

```
echo 1 > /sys/kernel/config/gpio-sim/gpio-bank0/live
```

the GPIO simulator performs approximately these operations internally:

**1. Create simulator instance**

Configfs creates a GPIO simulator instance.

**2. Allocate GPIO chip structure**

```
struct gpio_sim_chip *chip;
```

**3. Configure GPIO lines**

The simulator allocates storage for GPIO values and pull states.

**4. Create IRQ domain**

```
chip->irq_sim = devm_irq_domain_create_sim(
    dev, swnode, num_lines);
```

**5. Register GPIO controller**

```
gpiochip_add_data(...)
```

Result

Linux registers a new GPIO controller, which appears as `gpiochip1`.

These operations are reflected in the `gpio-sim.c` source code you inspected earlier.

## **3. Why does Linux assign the name gpiochip1?**

Linux maintains a global GPIO chip ID allocation mechanism.

When a GPIO controller registers, the GPIO subsystem assigns it a unique chip number.

In your QEMU system:

| GPIO chip | Controller     | Type                          |
| --------- | -------------- | ----------------------------- |
| gpiochip0 | PL061          | Virtual hardware controller   |
| gpiochip1 | GPIO Simulator | Software-generated controller |

If you create another simulator instance, it may become `gpiochip2`.

The number is an identifier assigned by Linux, not a hardware pin number.

## **4. What is the relationship between gpiochip and IRQ domain?**

This is the most interesting part of our experiment.

When the GPIO simulator creates a GPIO chip, it also creates an IRQ domain:

```
chip->irq_sim = devm_irq_domain_create_sim(
    dev, swnode, num_lines);
```

Think of it this way:

- `gpiochip1` represents the GPIO controller.
- Each GPIO line has an offset, such as 0 or 1.
- The IRQ domain provides mappings from GPIO line offsets to Linux IRQ numbers.

For example:

**Simulated GPIO controller — gpiochip1**

**GPIO line 0**

Offset 0

Linux IRQ A

**GPIO line 1**

Offset 1

Linux IRQ B

Illustrative mappings only. Linux IRQ numbers are allocated dynamically when mappings are created.

The mapping is created when a GPIO consumer requests an IRQ using:

```
irq = gpiod_to_irq(desc);
```

Internally, the GPIO simulator's `gpio_sim_to_irq()` callback calls:

```
irq_create_mapping(chip->irq_sim, offset);
```

That's why our previous driver could obtain an IRQ without having a physical interrupt controller.

## **5. One interesting experiment**

You can verify the GPIO chip registration and removal yourself.

Inside QEMU:

```
cat /sys/bus/gpio/devices/gpiochip1/dev
```

Then deactivate the simulator:

```
echo 0 > /sys/kernel/config/gpio-sim/gpio-bank0/live
```

Check:

```
ls /sys/bus/gpio/devices/
```

The simulator's GPIO chip should disappear.

You can activate it again:

```
echo 1 > /sys/kernel/config/gpio-sim/gpio-bank0/live
```

Linux will register the GPIO controller again. Its chip number may be reused, but you should not rely on that.

**The key takeaway:** `gpiochip1` is not created simply because a directory exists. The `live` operation causes the simulator driver to register a new `struct gpio_chip` with the Linux GPIO subsystem, along with its simulated IRQ domain.


**when i create a gpio-bank0 folder, some files like "live" are automatically created, why?**

Excellent question. This is where **configfs** comes into the picture. The files such as `live` are not ordinary files created by a shell command. They are dynamically exposed by the Linux kernel through the configfs framework.

Let's understand how this works.

## **1. What is configfs?**

Linux provides two related virtual filesystems:

| Filesystem | Purpose                                                         |
| ---------- | --------------------------------------------------------------- |
| sysfs      | Exposes kernel objects and their attributes to userspace        |
| configfs   | Allows userspace to create, configure and remove kernel objects |

We used configfs here:

```
/sys/kernel/config/gpio-sim/
```

The GPIO simulator registers itself as a configfs subsystem. This allows userspace to create GPIO simulator instances by creating directories.

## **2. Why does creating a directory create files?**

When you execute:

```
cd /sys/kernel/config/gpio-sim
mkdir gpio-bank0
```

The kernel does not simply create a directory on disk.

Instead, configfs invokes a callback registered by the GPIO simulator.

Conceptually, the implementation looks like this:

```
static struct config_item_type gpio_sim_type = {
    .ct_item_ops = &gpio_sim_item_ops,
    .ct_attrs = gpio_sim_attrs,
    .ct_owner = THIS_MODULE,
};
```

The `ct_attrs` member describes the attributes that should be exposed for this configfs object.

The GPIO simulator defines attributes such as:

- `live`
- `dev_name`

It also creates a nested configuration group for GPIO banks.

## **3. How does the kernel know which files to create?**

Consider a simplified example:

```
static struct configfs_attribute *gpio_sim_attrs[] = {
    &gpio_sim_attr_live,
    &gpio_sim_attr_dev_name,
    NULL,
};
```

Each attribute has callbacks for reading or writing it.

For example, conceptually:

```
static ssize_t live_store(struct config_item *item,
                          const char *buf,
                          size_t count)
{
    /* Handle userspace write to live */
}
```

When you execute:

```
echo 1 > live
```

configfs invokes the corresponding `store` callback.

The GPIO simulator then creates the actual GPIO controller.

So the important relationship is:

```
Userspace mkdir
      |
      v
configfs framework
      |
      v
GPIO simulator callbacks
      |
      v
Configfs attributes become visible
      |
      v
Userspace writes to live
      |
      v
GPIO controller gets registered
```

## **4. What happens internally when you write to live?**

There are two distinct operations:

**Operation A: Creating the directory**

```
mkdir gpio-bank0
```

This creates a configuration object. Configfs exposes its attributes, including `live`.

**Operation B: Activating the object**

```
echo 1 > gpio-bank0/live
```

This invokes the GPIO simulator's activation callback. The simulator allocates its resources, creates the IRQ domain and registers a `struct gpio_chip`.

These are two separate stages.

## **5. Try this experiment**

You can observe the difference yourself.

First:

```
cd /sys/kernel/config/gpio-sim
mkdir test-bank
ls test-bank
```

You should see the attributes and nested configuration group.

Now inspect:

```
cat test-bank/live
```

It should initially report an inactive state.

Then:

```
echo 1 > test-bank/live
cat test-bank/live
```

The instance becomes active, and a GPIO chip should be registered.

Finally:

```
echo 0 > test-bank/live
rmdir test-bank
```

This deactivates and removes the configuration object.

**The key concept to remember:** configfs lets kernel drivers expose configuration objects as directories and attributes. Creating a directory invokes kernel callbacks, and the driver defines which attributes appear inside it.

This is a very useful Linux mechanism. You'll encounter it in other areas too, including USB gadget configuration through `/sys/kernel/config/usb_gadget/`.

If you want, we can next inspect the actual configfs registration and attribute definitions in your `drivers/gpio/gpio-sim.c` source, rather than just the conceptual implementation.
