#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/miscdevice.h>
#include <linux/of.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

struct gpio_led_data {
	struct gpio_desc *led_gpio;
	struct miscdevice misc;
};

static ssize_t gpio_led_write(struct file* f, const char __user* buf, size_t len, loff_t *off)
{
	struct miscdevice* m = f->private_data;
	struct gpio_led_data* led = container_of(m, struct gpio_led_data, misc);
	char c;

	if(!len)
		return 0;

	if(copy_from_user(&c, buf, 1))
		return -EFAULT;

	switch(c)
	{
		case '0': gpiod_set_value_cansleep(led->led_gpio,0); break;
		case '1': gpiod_set_value_cansleep(led->led_gpio,1); break;
		default: return -EINVAL;
	}

	return len;
}

static ssize_t gpio_led_read(struct file* f, char __user* buf, size_t len, loff_t* off)
{
	struct miscdevice* m = f->private_data;
	struct gpio_led_data* led = container_of(m, struct gpio_led_data, misc);
	char c = gpiod_get_value_cansleep(led->led_gpio) ? '1' : '0';

	if(*off || !len)
		return 0;

	if(copy_to_user(buf,&c,1))
		return -EFAULT;

	*off = 1;
	return 1;
}

static const struct file_operations myled_fops = {
	.owner = THIS_MODULE,
	.write = gpio_led_write,
	.read = gpio_led_read,
};

static void gpio_led_unregister(void* data)
{
	misc_deregister(data);
}

static int gpio_led_probe(struct platform_device* pdev)
{
	struct gpio_led_data* led;
	int ret;

	led = devm_kzalloc(&pdev->dev, sizeof(*led), GFP_KERNEL);
	if(!led)
		return -ENOMEM;

	led->led_gpio = devm_gpiod_get(&pdev->dev, "led", GPIOD_OUT_LOW);
	if(IS_ERR(led->led_gpio))
		return dev_err_probe(&pdev->dev, PTR_ERR(led->led_gpio), "cannot get led gpio\n");

	led->misc.minor = MISC_DYNAMIC_MINOR;
	led->misc.name = "gpio-led";
	led->misc.fops = &myled_fops;
	led->misc.parent = &pdev->dev;

	ret = misc_register(&led->misc);
	if(ret)
		return ret;

	return devm_add_action_or_reset(&pdev->dev, gpio_led_unregister, &led->misc);
}

static const struct of_device_id myled_of_match[] = {
	{.compatible = "example,gpio-led"},
	{}
};

MODULE_DEVICE_TABLE(of, myled_of_match);

static struct platform_driver myled_driver = {
	.probe = gpio_led_probe,
	.driver = {
		.name = "gpio-led",
		.of_match_table = myled_of_match,
	}
};

module_platform_driver(myled_driver);

MODULE_LICENSE("GPL");

