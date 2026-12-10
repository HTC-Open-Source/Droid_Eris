/* drivers/input/misc/capella_cm3602.c
 *
 * Copyright (C) 2009 Google, Inc.
 * Author: Iliyan Malchev <malchev@google.com>
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/irq.h>
#include <linux/gpio.h>
#include <linux/input.h>
#include <linux/platform_device.h>
#include <linux/capella_cm3602.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/miscdevice.h>
#include <linux/switch.h>

#define D(x...) pr_info(x)

/*Delay 200ms when proximity interrupt*/
#define PROXIMITY_DETECT_DELAY	msecs_to_jiffies(200)
#define PROXIMITY_NO_DELAY	msecs_to_jiffies(0)

struct capella_cm3602_data {
	struct input_dev *input_dev;
	struct capella_cm3602_platform_data *pdata;
	int enabled;
} the_data;

static int misc_opened;

struct switch_dev *sdev;
int state;
static struct workqueue_struct *detect_wq;

static void detect_proximity_do_work(struct work_struct *work);
static DECLARE_DELAYED_WORK(detect_proximity_work, detect_proximity_do_work);

static int capella_cm3602_report(struct capella_cm3602_data *data)
{
	int val = gpio_get_value(data->pdata->p_out);

	int value1, value2;
	int retry_limit = 10;
	int irq = gpio_to_irq(data->pdata->p_out);

	do {
		value1 = gpio_get_value(data->pdata->p_out);
		set_irq_type(irq, value1 ?
				IRQF_TRIGGER_LOW : IRQF_TRIGGER_HIGH);
		value2 = gpio_get_value(data->pdata->p_out);
	} while (value1 != value2 && retry_limit-- > 0);

	if (val < 0) {
		pr_err("%s: gpio_get_value error %d\n", __func__, val);
		return val;
	}

	D("proximity %d\n", val);

	/* 0 is close, 1 is far */
	input_report_abs(data->input_dev, ABS_DISTANCE, val);
	input_sync(data->input_dev);

	state = val;
	queue_delayed_work(detect_wq, &detect_proximity_work,
			PROXIMITY_NO_DELAY);

	return val;
}

static void detect_proximity_do_work(struct work_struct *work)
{
	switch_set_state(sdev, state);
}

static irqreturn_t capella_cm3602_irq_handler(int irq, void *data)
{
	struct capella_cm3602_data *ip = data;

	capella_cm3602_report(ip);

	return IRQ_HANDLED;
}

static int capella_cm3602_enable(struct capella_cm3602_data *data)
{
	int rc;
	int irq = gpio_to_irq(data->pdata->p_out);

	D("%s\n", __func__);
	if (data->enabled) {
		D("%s: already enabled\n", __func__);
		return 0;
	}
	data->pdata->power(1);
	rc = gpio_direction_output(data->pdata->p_en, 0);
	data->enabled = !rc;
	if (!rc)
		capella_cm3602_report(data);

	enable_irq(irq);
	rc = set_irq_wake(irq, 1);
	if (rc < 0) {
		pr_err("%s: failed to set irq %d as a wake interrupt\n",
			__func__, irq);
	}

	return rc;
}

static int capella_cm3602_disable(struct capella_cm3602_data *data)
{
	int rc = -EIO;
	int irq = gpio_to_irq(data->pdata->p_out);

	D("%s\n", __func__);
	if (!data->enabled) {
		D("%s: already disabled\n", __func__);
		return 0;
	}
	rc = gpio_direction_output(data->pdata->p_en, 1);
	if (rc < 0)
		return rc;
	data->pdata->power(0);
	data->enabled = 0;

	disable_irq(irq);
	rc = set_irq_wake(irq, 0);
	if (rc < 0) {
		pr_err("%s: failed to set irq %d as a non-wake interrupt\n",
			__func__, irq);
	}

	return rc;
}

static ssize_t capella_cm3602_show(struct device *dev,
			struct device_attribute *attr,
			const char              *buf
			)
{
	char *s = buf;

	s += sprintf(s, "%s: the_data.enabled = %d\n",
					__func__, the_data.enabled);

	return s - buf;
}

static ssize_t capella_cm3602_store(struct device *dev,
			struct device_attribute *attr,
			const char              *buf,
			size_t                  count
			)
{
	ssize_t val;

	val = -1;
	sscanf(buf, "%u", &val);
	if (val < 0 || val > 1)
		return -EINVAL;

	/* Enable capella_cm3602*/
	if (val == 1)
		capella_cm3602_enable(&the_data);

	/* Disable capella_cm3602*/
	if (val == 0)
		return capella_cm3602_disable(&the_data);
}

static DEVICE_ATTR(proximity, 0666, capella_cm3602_show, capella_cm3602_store);

static int capella_cm3602_setup(struct capella_cm3602_data *ip)
{
	int rc = -EIO;
	struct capella_cm3602_platform_data *pdata = ip->pdata;
	int irq = gpio_to_irq(pdata->p_out);

	D("%s\n", __func__);

	rc = gpio_request(pdata->p_out, "gpio_proximity_out");
	if (rc < 0) {
		pr_err("%s: gpio %d request failed (%d)\n",
			__func__, pdata->p_out, rc);
		goto done;
	}

	rc = gpio_request(pdata->p_en, "gpio_proximity_en");
	if (rc < 0) {
		pr_err("%s: gpio %d request failed (%d)\n",
			__func__, pdata->p_en, rc);
		goto fail_free_p_out;
	}

	rc = gpio_direction_input(pdata->p_out);
	if (rc < 0) {
		pr_err("%s: failed to set gpio %d as input (%d)\n",
			__func__, pdata->p_out, rc);
		goto fail_free_p_en;
	}

	rc = request_irq(irq,
			capella_cm3602_irq_handler,
			IRQF_TRIGGER_HIGH | IRQF_TRIGGER_LOW,
			"capella_cm3602",
			ip);
	if (rc < 0) {
		pr_err("%s: request_irq(%d) failed for gpio %d (%d)\n",
			__func__, irq,
			pdata->p_out, rc);
		goto fail_free_p_en;
	}

	disable_irq(irq);

	goto done;

fail_free_p_en:
	gpio_free(pdata->p_en);
fail_free_p_out:
	gpio_free(pdata->p_out);
done:
	return rc;
}

static int capella_cm3602_open(struct inode *inode, struct file *file)
{
	D("%s\n", __func__);
	if (misc_opened)
		return -EBUSY;
	misc_opened = 1;
	return 0;
}

static int capella_cm3602_release(struct inode *inode, struct file *file)
{
	D("%s\n", __func__);
	misc_opened = 0;
	return capella_cm3602_disable(&the_data);
}

static long capella_cm3602_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	int val;
	D("%s cmd %d\n", __func__, _IOC_NR(cmd));
	switch (cmd) {
	case CAPELLA_CM3602_IOCTL_ENABLE:
		if (get_user(val, (unsigned long __user *)arg))
			return -EFAULT;
		if (val)
			return capella_cm3602_enable(&the_data);
		else
			return capella_cm3602_disable(&the_data);
		break;
	case CAPELLA_CM3602_IOCTL_GET_ENABLED:
		return put_user(the_data.enabled, (unsigned long __user *)arg);
		break;
	default:
		pr_err("%s: invalid cmd %d\n", __func__, _IOC_NR(cmd));
		return -EINVAL;
	}
}

static struct file_operations capella_cm3602_fops = {
	.owner = THIS_MODULE,
	.open = capella_cm3602_open,
	.release = capella_cm3602_release,
	.unlocked_ioctl = capella_cm3602_ioctl
};

struct miscdevice capella_cm3602_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "cm3602",
	.fops = &capella_cm3602_fops
};

static ssize_t proximity_print_name(struct switch_dev *sdev, char *buf)
{
	return sprintf(buf, "Proximity\n");
}

static int capella_cm3602_probe(struct platform_device *pdev)
{
	int rc = -EIO;
	struct input_dev *input_dev;
	struct capella_cm3602_data *ip;
	struct capella_cm3602_platform_data *pdata;

	struct class  *proximity_attr_class;
	struct device *proximity_attr_dev;

	D("%s: probe\n", __func__);

	sdev = kzalloc(sizeof(struct switch_dev), GFP_KERNEL);
	if (!sdev)
		return -ENOMEM;

	sdev->name = "proximity";
	sdev->print_name = proximity_print_name;

	rc = switch_dev_register(sdev);
	if (rc < 0)
		goto err_switch_dev_register;

	detect_wq = create_workqueue("detection");
	if (detect_wq  == NULL) {
		rc = -ENOMEM;
		goto err_create_detect_work_queue;
	}

	pdata = pdev->dev.platform_data;
	if (!pdata) {
		pr_err("%s: missing pdata!\n", __func__);
		goto done;
	}
	if (!pdata->power) {
		pr_err("%s: incomplete pdata!\n", __func__);
		goto done;
	}

	ip = &the_data;
	platform_set_drvdata(pdev, ip);

	D("%s: allocating input device\n", __func__);
	input_dev = input_allocate_device();
	if (!input_dev) {
		pr_err("%s: could not allocate input device\n", __func__);
		rc = -ENOMEM;
		goto done;
	}
	ip->input_dev = input_dev;
	ip->pdata = pdata;
	input_set_drvdata(input_dev, ip);

	input_dev->name = "proximity";

	set_bit(EV_ABS, input_dev->evbit);
	input_set_abs_params(input_dev, ABS_DISTANCE, 0, 1, 0, 0);

	D("%s: registering input device\n", __func__);
	rc = input_register_device(input_dev);
	if (rc < 0) {
		pr_err("%s: could not register input device\n", __func__);
		goto err_free_input_device;
	}

	D("%s: registering misc device\n", __func__);
	rc = misc_register(&capella_cm3602_misc);
	if (rc < 0) {
		pr_err("%s: could not register misc device\n", __func__);
		goto err_unregister_input_device;
	}

	proximity_attr_class = class_create(THIS_MODULE, "sensors");
	if (IS_ERR(proximity_attr_class)) {
		printk(KERN_ERR"%s: class_create failed\n", __func__);
		rc = PTR_ERR(proximity_attr_class);
		proximity_attr_class = NULL;
		goto err_create_class;
	}

	proximity_attr_dev = device_create(proximity_attr_class,
					NULL, 0, "%s", "proximity_sensor");
	if (unlikely(IS_ERR(proximity_attr_dev))) {
		printk(KERN_ERR"%s: device create failed\n", __func__);
		rc = PTR_ERR(proximity_attr_dev);
		proximity_attr_dev = NULL;
		goto err_create_proximity_attr_device;
	}

	rc = device_create_file(proximity_attr_dev, &dev_attr_proximity);
	if (rc) {
		printk(KERN_ERR"%s: device_create_file failed\n", __func__);
		goto err_create_proximity_device_file;
	}

	rc = capella_cm3602_setup(ip);
	if (!rc)
		goto done;

err_create_proximity_device_file:
	device_unregister(proximity_attr_dev);
err_create_proximity_attr_device:
	class_destroy(proximity_attr_class);
err_create_class:
	misc_deregister(&capella_cm3602_misc);
err_unregister_input_device:
	input_unregister_device(input_dev);
err_free_input_device:
	input_free_device(input_dev);
err_create_detect_work_queue:
	switch_dev_unregister(sdev);
done:
	return rc;

err_switch_dev_register:
	printk(KERN_ERR "Proximity: Failed to register switch dev!\n");
	return rc;
}

static struct platform_driver capella_cm3602_driver = {
	.probe = capella_cm3602_probe,
	.driver = {
		.name = CAPELLA_CM3602,
		.owner = THIS_MODULE
	},
};

static int __init capella_cm3602_init(void)
{
	return platform_driver_register(&capella_cm3602_driver);
}

device_initcall(capella_cm3602_init);

