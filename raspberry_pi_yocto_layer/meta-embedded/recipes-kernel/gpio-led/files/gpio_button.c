#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/err.h>
#include <linux/gpio/consumer.h>
#include <linux/of.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include "button_led_trigger.h"

#define DEBOUNCE_MS 50

struct gpio_button_data
{
	struct gpio_desc* button;
	struct device* dev;
	int irq;

	struct delayed_work debounce_work;
};


static ssize_t state_show(struct device* dev, struct device_attribute* attr, char* buf)
{
	struct gpio_button_data* data = dev_get_drvdata(dev);
	int value = gpiod_get_value_cansleep(data->button);
	return sysfs_emit(buf, "%d\n", value);
}

static DEVICE_ATTR_RO(state);

static void gpio_debounce_work(struct work_struct* work)
{
	struct gpio_button_data* data = container_of(to_delayed_work(work), struct gpio_button_data, debounce_work);

	int value;
	value = gpiod_get_value_cansleep(data->button);

	if(value < 0)
	{
		return;
	}

	dev_info(data->dev,"Button state:%d\n",value);
	button_led_trigger_event(value == 0);

}

static irqreturn_t gpio_button_irq_handler(int irq, void* dev_id)
{
	struct gpio_button_data* data = dev_id;

	mod_delayed_work(system_wq, &data->debounce_work, msecs_to_jiffies(DEBOUNCE_MS));

	return IRQ_HANDLED;
}



static int gpio_button_probe(struct platform_device* pdev)
{
	struct gpio_button_data* data;
	int ret;
	dev_info(&pdev->dev, "GPIO Button driver probe started \n");

	data = devm_kzalloc(&pdev->dev, sizeof(*data), GFP_KERNEL);

	if(!data)
	{
		return -ENOMEM;
	}

	data->button = devm_gpiod_get(&pdev->dev,"button", GPIOD_IN);

	if(IS_ERR(data->button))
	{
		return dev_err_probe(&pdev->dev, PTR_ERR(data->button),"Could not get button GPIO\n");

	}

	data->dev = &pdev->dev;
	platform_set_drvdata(pdev,data);

	data->irq = gpiod_to_irq(data->button);

	INIT_DELAYED_WORK(&data->debounce_work, gpio_debounce_work);
	if(data->irq < 0)
	{
		return dev_err_probe(&pdev->dev, data->irq, "Faile dto get IRQ number\n");
	}

	ret = devm_request_threaded_irq(&pdev->dev, data->irq, NULL, gpio_button_irq_handler, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING | IRQF_ONESHOT, dev_name(&pdev->dev), data);
	if(ret < 0)
	{
		return dev_err_probe(&pdev->dev, ret, "Failed to request GPIO iRQ\n");
	}

	ret = device_create_file(&pdev->dev, &dev_attr_state);

	if(ret)
	{
		return dev_err_probe(&pdev->dev, ret, "Failed to create state attribute\n");
	}

	dev_info(&pdev->dev, "GPIO Button registered successfully \n");

	return 0;

}


static void  gpio_button_remove(struct platform_device* pdev)
{
	struct gpio_button_data* data = platform_get_drvdata(pdev);
	device_remove_file(&pdev->dev, &dev_attr_state);

	cancel_delayed_work_sync(&data->debounce_work);
}


static const struct of_device_id gpio_button_of_match[] = {
	{.compatible = "example,gpio-button"},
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
