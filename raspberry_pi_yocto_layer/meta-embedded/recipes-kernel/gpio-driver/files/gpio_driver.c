#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/module.h>
#include <linux/init.h>

#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/delay.h>

static struct gpio_desc* led_gpio;
static struct gpio_desc* button_gpio;
static int button_irq;

static struct gpiod_lookup_table gpio_lookup_table =
{
	.dev_id = "gpio-consumer",
	.table = {
		GPIO_LOOKUP("gpio-sim.0:node0", 0, "led", GPIO_ACTIVE_HIGH),
		GPIO_LOOKUP("gpio-sim.0:node0", 1, "button", GPIO_ACTIVE_HIGH),
		{}
	},
};

static irqreturn_t button_irq_handler(int irq, void* dev_id)
{
	struct gpio_desc* gpio = dev_id;
	int value;
	value = gpiod_get_value_cansleep(gpio);

	if(value < 0)
	{
		pr_err("gpio-driver: Failed to read the button \n");
		return IRQ_HANDLED;
	}

	pr_info("gpio-driver: Button Interrupt: %d\n",value);
	return IRQ_HANDLED;
}



static struct platform_device* gpio_platform_device;

static int gpio_driver_probe(struct platform_device* pdev)
{
	int ret;
	pr_info("gpio-driver: probe started");

	led_gpio = gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW);

	button_gpio = gpiod_get(&pdev->dev, "button", GPIOD_IN);

	button_irq = gpiod_to_irq(button_gpio);

	if(button_irq < 0)
	{
		ret = button_irq;
		pr_err("gpio-driver: failed to get button irq: %d\n",ret);
		gpiod_put(button_gpio);
		gpiod_put(led_gpio);
		return ret;
	}

	pr_info("gpio-driver: Button GPIO mapped to IRQ: %d\n", button_irq);
	ret = request_threaded_irq(button_irq, NULL, button_irq_handler, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING | IRQF_ONESHOT, "gpio-driver-button", button_gpio);

	if(ret)
	{
		pr_err("gpio-driver: Failed to request IRQ: %d\n",ret);
		gpiod_put(button_gpio);
		gpiod_put(led_gpio);
		return ret;
	}
	pr_info("gpio-driver: Button IRQ registered successfully\n");

	if(IS_ERR(button_gpio))
	{
		ret = PTR_ERR(button_gpio);
		pr_err("gpio-driver: Failed to get Button GPIO: %d\n", ret);
		gpiod_put(button_gpio);
		gpiod_put(led_gpio);
		return ret;
	}

	if(IS_ERR(led_gpio))
	{
		ret = PTR_ERR(led_gpio);
		pr_err("gpio-driver: Failed to get GPIO: %d\n", ret);
		gpiod_put(button_gpio);
		gpiod_put(led_gpio);
		return ret;
	}

	pr_info("gpio-driver: GPIO successfully requested\n");

	for(int i = 0; i < 5; i++)
	{
		gpiod_set_value_cansleep(led_gpio,1);
		pr_info("gpio-driver: GPIO HIGH\n");


		msleep(500);

		gpiod_set_value_cansleep(led_gpio,0);
		pr_info("gpio-driver: GPIO LOW\n");

		msleep(500);
	}

	for(int i = 0; i < 5; i++)
	{
		int value;
		value = gpiod_get_value_cansleep(button_gpio);

		if(value < 0)
		{
			pr_err("gpio-driver: failed to read button value\n");
			break;
		}
		pr_info("gpio-driver: button value: %d\n",value);

		msleep(1000);

	}


	gpiod_set_value_cansleep(led_gpio,1);

	pr_info("gpio-driver: GPIO left HIGH\n");
	return 0;
}

static void gpio_driver_remove(struct platform_device* pdev)
{
	free_irq(button_irq, button_gpio);
	gpiod_set_value_cansleep(led_gpio,0);
	gpiod_put(led_gpio);
	gpiod_put(button_gpio);
	pr_info("gpio-driver: GPIO released\n");
}

static struct platform_driver gpio_platform_driver = {
	.probe = gpio_driver_probe,
	.remove = gpio_driver_remove,
	.driver = {.name = "gpio-consumer"},
};



static int __init gpio_driver_init(void)
{
	int ret;
	pr_info("gpio-driver: module loading\n");

	gpiod_add_lookup_table(&gpio_lookup_table);

	ret = platform_driver_register(&gpio_platform_driver);

	if(ret)
	{
		gpiod_remove_lookup_table(&gpio_lookup_table);
		return ret;
	}

	gpio_platform_device = platform_device_register_simple("gpio-consumer", PLATFORM_DEVID_NONE, NULL, 0);

	if(IS_ERR(gpio_platform_device))
	{
		ret = PTR_ERR(gpio_platform_device);
		platform_driver_unregister(&gpio_platform_driver);
		gpiod_remove_lookup_table(&gpio_lookup_table);
		return ret;
	}

	pr_info("gpio-driver: Module loaded\n");
	return 0;
}

static void __exit gpio_driver_exit(void)
{
	pr_info("gpio-driver: module unloading\n");
	platform_driver_unregister(&gpio_platform_driver);
	gpiod_remove_lookup_table(&gpio_lookup_table);

	pr_info("gpio-driver: module unloaded\n");
}

module_init(gpio_driver_init);
module_exit(gpio_driver_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learner");
MODULE_DESCRIPTION("GPIO learning kernel module");
