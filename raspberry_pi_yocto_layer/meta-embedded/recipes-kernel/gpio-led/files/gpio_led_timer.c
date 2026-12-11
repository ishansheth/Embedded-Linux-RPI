#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/leds.h>
#include <linux/of.h>
#include <linux/err.h>
#include "button_led_trigger.h"

static struct led_trigger button_trigger = {
	.name = "button-trigger",
};

struct gpio_led_data
{
	struct gpio_desc* led_gpio;
	struct led_classdev cdev;
};


void button_led_trigger_event(int state)
{
	led_trigger_event(&button_trigger, state ? 1 : 0);
}


static int gpio_led_set_brightness(struct led_classdev* cdev, enum led_brightness brightness)
{
	struct gpio_led_data* data = container_of(cdev, struct gpio_led_data, cdev);
	gpiod_set_value_cansleep(data->led_gpio, brightness ? 1 : 0);
	return 0;
}

static int gpio_led_probe(struct platform_device* pdev)
{
	struct gpio_led_data* data;
	int ret;

	dev_info(&pdev->dev, "GPIO led driver probe started \n");
	data = devm_kzalloc(&pdev->dev, sizeof(*data), GFP_KERNEL);

	if(!data)
		return -ENOMEM;

	data->led_gpio = devm_gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW);

	if(IS_ERR(data->led_gpio))
		return dev_err_probe(&pdev->dev, PTR_ERR(data->led_gpio), "Failed to get LED GPIO\n");

	data->cdev.name = "gpio-led";
	data->cdev.max_brightness = 1;
	data->cdev.brightness_set_blocking = gpio_led_set_brightness;
	data->cdev.default_trigger = "button-trigger";

	ret = devm_led_classdev_register(&pdev->dev, &data->cdev);
	if(ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to register LED class device\n");

	platform_set_drvdata(pdev,data);

	dev_info(&pdev->dev, "GPIO LED registered successfully\n");

	return 0;
}


static void gpio_led_remove(struct platform_device* pdev)
{
	dev_info(&pdev->dev, "GPIO LED driver removed \n");
}

static const struct of_device_id gpio_led_of_match[] = {
	{.compatible = "example,gpio-led"},
	{}
};

MODULE_DEVICE_TABLE(of, gpio_led_of_match);

static struct platform_driver gpio_led_driver = {
	.probe = gpio_led_probe,
	.remove = gpio_led_remove,
	.driver = {
		.name = "gpio-led",
		.of_match_table = gpio_led_of_match,
	},
};


static int __init  gpio_led_init(void)
{
	int ret;

	ret = led_trigger_register(&button_trigger);

	if(ret)
	{
		return ret;
	}

	ret = platform_driver_register(&gpio_led_driver);
	if(ret)
	{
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

EXPORT_SYMBOL_GPL(button_led_trigger_event);
MODULE_LICENSE("GPL");
