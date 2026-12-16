## **GPIO Wiring**

- For this driver, we use GPIO27 as an input and four legged button. 

*GPIO27 -> One Side of the button , Other side of button <- GND*

## **Using Button as an input to GPIO**

Here we will use GPIO pin as an input and button will be the input device. If you have read ![LED_Driver](https://github.com/ishansheth/Embedded-Linux-RPI/blob/main/raspberry_pi_yocto_layer/meta-embedded/GPIO_LED_Driver.md)
then this will be easy to understand.

**Create Module source file**

- Create gpio_button.c and add the following code.

```
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/of.h>
#include <linux/err.h>
#include <linux/device.h>

struct gpio_button_data
{
    struct gpio_desc *button_gpio;
};

```

- Add the `probe()` function

```
static int gpio_button_probe(struct platform_device *pdev)
{
    struct gpio_button_data *data;

    dev_info(&pdev->dev, "GPIO button driver probe started\n");

    data = devm_kzalloc(&pdev->dev, sizeof(*data), GFP_KERNEL);

    if (!data)
        return -ENOMEM;

    data->button_gpio = devm_gpiod_get(&pdev->dev,
                                       "button",
                                       GPIOD_IN);

    if (IS_ERR(data->button_gpio))
        return dev_err_probe(&pdev->dev,
                             PTR_ERR(data->button_gpio),
                             "Failed to get button GPIO\n");

    platform_set_drvdata(pdev, data);

    dev_info(&pdev->dev, "GPIO button registered successfully\n");

    return 0;
}

```

Let's understand the new API:

`devm_gpiod_get()`

Requests the GPIO descriptor associated with the "button" connection in Device Tree.

`GPIOD_IN`

Configures the GPIO as an input.

`platform_set_drvdata()`

Stores our driver data so that we can retrieve it later from other driver callbacks.

**Sysfs `state` attribute**

We will show current state of button with the `state` attribute. Add below function.

```
static ssize_t button_state_show(struct device *dev,
                                 struct device_attribute *attr,
                                 char *buf)
{
    struct gpio_button_data *data = dev_get_drvdata(dev);

    int value = gpiod_get_value_cansleep(data->button_gpio);

    return sysfs_emit(buf, "%d\n", value);
}

static DEVICE_ATTR_RO(state);
```

**Register Sysfs attribute**

- Inside your `gpio_button_probe()` function, after successfully acquiring the GPIO, add:

```
ret = device_create_file(&pdev->dev, &dev_attr_state);

if (ret)
    return dev_err_probe(&pdev->dev, ret,
                         "Failed to create state attribute\n");
```

**Remove Sysfs attribute**

- Add below function

```
static void gpio_button_remove(struct platform_device *pdev)
{
    device_remove_file(&pdev->dev, &dev_attr_state);

    dev_info(&pdev->dev, "GPIO button driver removed\n");
}
```

**Register driver and OF match table**

```
static const struct of_device_id gpio_button_of_match[] = {
    { .compatible = "example,gpio-button" },
    {}
};

MODULE_DEVICE_TABLE(of, gpio_button_of_match);

static struct platform_driver gpio_button_driver = {
    .probe = gpio_button_probe,
    .remove = gpio_button_remove,
    .driver = {
        .name = "gpio-button",
        .of_match_table = gpio_button_of_match,
    },
};

module_platform_driver(gpio_button_driver);

MODULE_LICENSE("GPL");
```

**Device tree overlay for the button**

- Create `gpio-button-overlay.dts`

```
/dts-v1/;
/plugin/;

/ {
    compatible = "brcm,bcm2837";

    fragment@0 {
        target = <&gpio>;

        __overlay__ {
            gpio_button_pins: gpio_button_pins {
                brcm,pins = <27>;
                brcm,function = <0>;  /* GPIO input */
                brcm,pull = <2>;      /* Pull-up */
            };
        };
    };

    fragment@1 {
        target-path = "/";

        __overlay__ {
            gpio_button {
                compatible = "example,gpio-button";

                button-gpios = <&gpio 27 0>;

                pinctrl-names = "default";
                pinctrl-0 = <&gpio_button_pins>;

                status = "okay";
            };
        };
    };
};
```

Here *GPIO27* is used as an input. 

**Understand the two fragments:**

```
gpio_button_pins: gpio_button_pins {
    brcm,pins = <27>;
    brcm,function = <0>;
    brcm,pull = <2>;
};
```

This creates a pinctrl configuration for GPIO27.
- brcm,pins: selects GPIO27.
- brcm,function: configures it as input.
- brcm,pull: enables the internal pull-up.

Create the platform device:

```
gpio_button {
    compatible = "example,gpio-button";
    button-gpios = <&gpio 27 0>; 

    pinctrl-names = "default";
    pinctrl-0 = <&gpio_button_pins>;
};
```

This creates the platform device that matches your driver's OF table.

**Building module and DTO**

- Create a recipe for compiling the _gpio-button_ driver and _gpio-button-overlay_
- Add the necessary configuration in the image build recipe(embedded-linux-image.bb) so that .dtbo file appears in _/boot/overlay_ folder in the RPI
- Add the necessary configuration in __conf/local.conf_ so that config.txt file in _/boot_ has an entry: `dtoverlay+=gpio-button-overlay`

**Verify**
- After boot, check the dmesg. Check if `probe()` function fromt he driver was called
- Check the sysfs directory `cat /sys/devices/platform/gpio-button/state`. This would show the current state of the button.
- With current device tree: In the _Released_ state of button, it would show _1_. When _Pressed_ it would show _0_.
- Use this command to monitor: `watch -n 0.2 cat /sys/devices/platform/gpio-button/state`

## **Trigger Intrrupt with Button**

We'll use these kernel APIs:
- gpiod_to_irq() — converts the GPIO descriptor into an IRQ number.
- request_irq() — registers our interrupt handler.
- free_irq() — releases the IRQ when the driver is removed.

Add the below interrupt handler function in the `gpio-button.c` module source file

```
static irqreturn_t gpio_button_irq_handler(int irq, void *dev_id)
{
    struct gpio_button_data *data = dev_id;
    int value;

    value = gpiod_get_value_cansleep(data->button);

    if (value < 0)
        return IRQ_HANDLED;

    dev_info(data->dev, "Button state: %d\n", value);

    return IRQ_HANDLED;
}

```

**Register interrupt in probe()**

After successfully obtaining the GPIO descriptor, add:

```
data->dev = &pdev->dev;

/* Convert GPIO descriptor to IRQ number */
data->irq = gpiod_to_irq(data->button);

if (data->irq < 0)
    return dev_err_probe(&pdev->dev, data->irq,
                         "Failed to get IRQ number\n");

/* Register threaded interrupt handler */
ret = devm_request_threaded_irq(
    &pdev->dev,
    data->irq,
    NULL,
    gpio_button_irq_handler,
    IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
    dev_name(&pdev->dev),
    data
);

if (ret)
    return dev_err_probe(&pdev->dev, ret,
                         "Failed to request GPIO IRQ\n");
```


Built the image and boot. After boot, check dmesg.

*Note: A button can produce multiple interrupts due to rapind transition. So many logs will be visible in dmesg. For this, deouncing is necessary.*

## **Debouncing for the button**

The idea:
1. GPIO interrupt occurs.
2. Instead of reading the GPIO immediately, schedule delayed work.
3. Wait for 50 ms.
4. Read the GPIO after the contacts have settled.
5. Report the stable state.

- Add the header: `#include <linux/workqueue.h>`
- Extend the driver structure:
  ```
      struct gpio_button_data
    {
        struct gpio_desc *button;
        struct device *dev;
        int irq;
    
        struct delayed_work debounce_work;
    };
  ```

- Add the delayed work function:

  This function `gpio_button_debounce_work` will scheduled by the interrupt handler when its triggered.
  
  ```
    #define DEBOUNCE_MS 50
    
    static void gpio_button_debounce_work(struct work_struct *work)
    {
        struct gpio_button_data *data =
            container_of(to_delayed_work(work),
                         struct gpio_button_data,
                         debounce_work);
    
        int value;
    
        value = gpiod_get_value_cansleep(data->button);
    
        if (value < 0) {
            dev_err(data->dev, "Failed to read GPIO\n");
            return;
        }
    
        dev_info(data->dev, "Stable button state: %d\n", value);
    }
  ```

- Modify the interrupt handler:

    In the interrupt handler, we just scheduled the delayed work funciton to be executed.
  
    ```
    static irqreturn_t gpio_button_irq_handler(int irq, void *dev_id)
    {
        struct gpio_button_data *data = dev_id;
    
        mod_delayed_work(system_wq,
                         &data->debounce_work,
                         msecs_to_jiffies(DEBOUNCE_MS));
    
        return IRQ_HANDLED;
    }
    ```
 
    The important function is `mod_delayed_work()`. Unlike simply queueing work, it moves an already-pending work item to the new deadline. Therefore, if another bounce occurs, the 50 ms timer starts again.
    This is called a trailing-edge debounce strategy.

- Initialize the work item in `probe()`

    Before registering the IRQ, initialize the delayed work:
    ``
    INIT_DELAYED_WORK(&data->debounce_work,
                  gpio_button_debounce_work);
    ``

- A few important details:
    - INIT_DELAYED_WORK() initializes the delayed work.
    - container_of() retrieves our driver structure from the work item.
    - gpiod_get_value_cansleep() is safe here because workqueue callbacks run in process context.
    - 50 ms is a starting debounce interval, not a universal value.


- With these changes in IRQ handler and probe() function, the number of interrupts in dmesg should be correct


## **Control LED with Button**

We have the button driver which takes an input from GPIO and LED driver which is an output GPIO. We will now create a link between them means connecting button to LED. Pressing a button will switch ON LED.

Three possible approaches

|Approach               |	How it works                                                |	When to use                         |
|-----------------------|---------------------------------------------------------------|---------------------------------------|
|LED subsystem          |	Button driver requests an LED through the LED class API     |	Standard Linux LED control          |
|Shared kernel interface|	LED driver exports an API that another driver calls         |	Drivers with a deliberate dependency|
|Input subsystem        |	Button driver reports key events; userspace controls LED	|Standard keyboard/button input         |


**Recommended architecture: LED class + custom trigger**

The implementation requires two changes:
1. LED driver: Register an LED class device using struct led_classdev. Its brightness callback will control GPIO17 using gpiod_set_value_cansleep().
2. Button driver: Register a custom LED trigger. When the button's debounced state changes, call led_trigger_event() to turn the LED on or off.

Why this is a good design
- The button driver doesn't need to know which GPIO controls the LED.
- The LED driver doesn't need to know anything about the button.
- You can later connect another event source to the same LED.
- You can also control the LED through the standard LED interface in /sys/class/leds/.

This is an example of loose coupling between kernel drivers.

**Changes in LED driver**

- Add the header file `button_led_trigger.h` where both drivers can access it.
- Add following content:

  ```
      #ifndef BUTTON_LED_TRIGGER_H
      #define BUTTON_LED_TRIGGER_H

          void button_led_trigger_event(int state);

      #endif

  ```

- Modify the LED driver: add trigger related definition
  ```
    #include <linux/leds.h>
    #include <linux/errno.h>
    #include "button_led_trigger.h"
    
    static struct led_trigger button_trigger = {
        .name = "button-trigger",
    };

  ```
- Implement the exported event function:
  ```
      void button_led_trigger_event(int state)
      {
        led_trigger_event(&button_trigger,
                          state ? LED_FULL : LED_OFF);
      }
    
      EXPORT_SYMBOL_GPL(button_led_trigger_event);

  ```

- Attach your LED to the trigger in the probe() function
  ```
    data->cdev.name = "gpio-led";
    data->cdev.max_brightness = 1;
    data->cdev.brightness_set_blocking = gpio_led_set_brightness;
    data->cdev.default_trigger = "button-trigger";
  ```

- Register the trigger during module initialization

  Replace `module_platform_driver(gpio_led_driver);` with below snippet

  ```
          static int __init gpio_led_init(void)
          {
            int ret;
        
            ret = led_trigger_register(&button_trigger);
            if (ret)
                return ret;
        
            ret = platform_driver_register(&gpio_led_driver);
            if (ret) {
                led_trigger_unregister(&button_trigger);
                return ret;
            }
        
            return 0;
          }
    
        static void __exit gpio_led_exit(void)
        {
            platform_driver_unregister(&gpio_led_driver);
            led_trigger_unregister(&button_trigger);
        }
    
        module_init(gpio_led_init);
        module_exit(gpio_led_exit);
    
  ```

  I recommend registering the trigger during module initialization rather than in gpio_led_probe(). This ensures the trigger exists before the LED class device is registered, even if the button driver probes first.

- Verify:

  Check : `cat /sys/class/leds/gpio-led/trigger`
  Output should be:
      none [button-trigger] ...


**Changes in Button Driver**

- In gpio_button.c, add:
  ```
    #include "button_led_trigger.h"
  ```
- In your existing `gpio_button_debounce_work()`, after successfully reading the GPIO, add:

  `button_led_trigger_event(value == 0);`

- Build both of the drivers and then image

- Check the module dependency:
  `modinfo gpio_button | grep depends`

  Because gpio_button calls a function exported by `gpio_led`, the button module depends on the LED module.
  You should see `gpio_led` listed as a dependency (assuming that is the module name generated from your LED module).
  
