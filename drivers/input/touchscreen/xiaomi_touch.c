// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi touch feature interface (/dev/xiaomi-touch, /sys/class/touch/touch_dev,
 * /proc/last_touch_events, input "xiaomi-touch") reconstructed from liuqin stock
 * xiaomi_touch.ko (@0x2cac / @0x33a4) with dual HyperOS 3 + LineageOS 24 ioctl ABI.
 */
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/input.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/xiaomi_touch.h>

#define TOUCH_MAGIC			'T'
#define TOUCH_MODE_STORE_MAX		64
#define LAST_TOUCH_EVENTS_MAX		128
#define TOUCH_DEBUG_LEVEL_MODE		18

struct last_touch_event {
	int slot;
	int state;
	ktime_t time;
};

struct xiaomi_touch_pdata {
	const char *name;
	struct device *dev;
	struct class *touch_class;
	struct device *touch_dev;
	struct input_dev *input_dev;
	struct proc_dir_entry *proc_entry;
	struct xiaomi_touch_interface *iface;
	struct mutex lock;
	int mode_vals[TOUCH_MODE_STORE_MAX];
	int palm_sensor;
	int p_sensor;
	int touch_dfs_test;
	int pen_connect_strategy;
	int resolution_factor;
	int bump_sample_rate;
	int fod_press_status;
	int mi_log_level;
};

static struct xiaomi_touch_pdata *g_touch_pdata;

static DEFINE_SPINLOCK(last_events_lock);
static struct last_touch_event last_events[LAST_TOUCH_EVENTS_MAX];
static unsigned int last_events_head;
static unsigned int last_events_count;

void last_touch_events_collect(int slot, int state)
{
	unsigned long flags;
	unsigned int idx;

	spin_lock_irqsave(&last_events_lock, flags);
	idx = last_events_head;
	last_events[idx].slot = slot;
	last_events[idx].state = state;
	last_events[idx].time = ktime_get();
	last_events_head = (idx + 1) % LAST_TOUCH_EVENTS_MAX;
	if (last_events_count < LAST_TOUCH_EVENTS_MAX)
		last_events_count++;
	spin_unlock_irqrestore(&last_events_lock, flags);
}
EXPORT_SYMBOL_GPL(last_touch_events_collect);

int xiaomi_touch_mievent_report_int(int code, int value)
{
	return 0;
}
EXPORT_SYMBOL_GPL(xiaomi_touch_mievent_report_int);

int xiaomi_touch_mievent_report_str(int code, const char *str)
{
	return 0;
}
EXPORT_SYMBOL_GPL(xiaomi_touch_mievent_report_str);

int xiaomitouch_register_modedata(int touch_id,
				  struct xiaomi_touch_interface *data)
{
	if (!g_touch_pdata || !data)
		return -EINVAL;

	mutex_lock(&g_touch_pdata->lock);
	g_touch_pdata->iface = data;
	mutex_unlock(&g_touch_pdata->lock);
	pr_info("xiaomi_touch: registered modedata for touch_id=%d (%s)\n",
		touch_id, data->touch_vendor ? data->touch_vendor : "unknown");
	return 0;
}
EXPORT_SYMBOL_GPL(xiaomitouch_register_modedata);

static int last_touch_events_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	unsigned int i, start, count;
	struct last_touch_event copy[LAST_TOUCH_EVENTS_MAX];

	spin_lock_irqsave(&last_events_lock, flags);
	count = last_events_count;
	start = (last_events_head + LAST_TOUCH_EVENTS_MAX - count) %
		LAST_TOUCH_EVENTS_MAX;
	for (i = 0; i < count; i++)
		copy[i] = last_events[(start + i) % LAST_TOUCH_EVENTS_MAX];
	spin_unlock_irqrestore(&last_events_lock, flags);

	for (i = 0; i < count; i++) {
		struct timespec64 ts = ktime_to_timespec64(copy[i].time);

		seq_printf(m, "[%lld.%06ld] slot=%d state=%s\n",
			   (long long)ts.tv_sec, ts.tv_nsec / 1000,
			   copy[i].slot, copy[i].state ? "DOWN" : "UP");
	}
	return 0;
}

static int xiaomi_touch_open(struct inode *inode, struct file *file)
{
	file->private_data = g_touch_pdata;
	return 0;
}

static long xiaomi_touch_ioctl(struct file *file, unsigned int cmd,
			       unsigned long arg)
{
	struct xiaomi_touch_pdata *pdata = g_touch_pdata;
	unsigned int nr = _IOC_NR(cmd);
	unsigned int size = _IOC_SIZE(cmd);
	int ret = 0;

	if (!pdata)
		return -ENODEV;

	if (_IOC_TYPE(cmd) != TOUCH_MAGIC)
		return -ENOTTY;

	mutex_lock(&pdata->lock);

	/*
	 * LineageOS 24 ABI: _IOW/_IOR('T', 0/1, struct xiaomi_touch_mode_request)
	 * where _IOC_SIZE(cmd) == sizeof(struct xiaomi_touch_mode_request) (8B).
	 */
	if (size == sizeof(struct xiaomi_touch_mode_request)) {
		struct xiaomi_touch_mode_request req;

		if (copy_from_user(&req, (void __user *)arg, sizeof(req))) {
			ret = -EFAULT;
			goto out_unlock;
		}
		if (nr == XIAOMI_SET_CUR_VALUE) {
			if (req.mode >= 0 && req.mode < TOUCH_MODE_STORE_MAX)
				pdata->mode_vals[req.mode] = req.value;
			if (pdata->iface && pdata->iface->set_mode_value)
				ret = pdata->iface->set_mode_value(req.mode, req.value);
		} else if (nr == XIAOMI_GET_CUR_VALUE) {
			if (pdata->iface && pdata->iface->get_mode_value)
				req.value = pdata->iface->get_mode_value(req.mode, nr);
			else if (req.mode >= 0 && req.mode < TOUCH_MODE_STORE_MAX)
				req.value = pdata->mode_vals[req.mode];
			else
				req.value = 0;
			if (copy_to_user((void __user *)arg, &req, sizeof(req)))
				ret = -EFAULT;
		} else {
			ret = -EINVAL;
		}
		goto out_unlock;
	}

	/*
	 * Stock HyperOS 3 ABI (xiaomi_touch.ko @ 0x2cac): _IO('T', 0..7) with
	 * user buffer int s[256] (s[0]=touch_id/ret, s[1]=mode, s[2]=val/len).
	 */
	{
		int *s = kzalloc(XIAOMI_TOUCH_MAX_BUF_SIZE * sizeof(int), GFP_KERNEL);

		if (!s) {
			ret = -ENOMEM;
			goto out_unlock;
		}
		if (copy_from_user(s, (void __user *)arg,
				   XIAOMI_TOUCH_MAX_BUF_SIZE * sizeof(int))) {
			kfree(s);
			ret = -EFAULT;
			goto out_unlock;
		}

		switch (nr) {
		case XIAOMI_SET_CUR_VALUE:
			if (s[0] == TOUCH_DEBUG_LEVEL_MODE) {
				pdata->mi_log_level = (s[1] == 1) ? 2 : 1;
				s[0] = 0;
			} else {
				if (s[1] >= 0 && s[1] < TOUCH_MODE_STORE_MAX)
					pdata->mode_vals[s[1]] = s[2];
				s[0] = (pdata->iface && pdata->iface->set_mode_value) ?
				       pdata->iface->set_mode_value(s[1], s[2]) : 0;
			}
			break;
		case XIAOMI_GET_CUR_VALUE:
		case XIAOMI_GET_DEF_VALUE:
		case XIAOMI_GET_MIN_VALUE:
		case XIAOMI_GET_MAX_VALUE:
			if (pdata->iface && pdata->iface->get_mode_value)
				s[0] = pdata->iface->get_mode_value(s[1], nr);
			else if (s[1] >= 0 && s[1] < TOUCH_MODE_STORE_MAX)
				s[0] = pdata->mode_vals[s[1]];
			else
				s[0] = 0;
			break;
		case XIAOMI_GET_MODE_VALUE:
			if (pdata->iface && pdata->iface->get_mode_all)
				ret = pdata->iface->get_mode_all(s[1], s);
			break;
		case XIAOMI_RESET_MODE:
			if (s[1] >= 0 && s[1] < TOUCH_MODE_STORE_MAX)
				pdata->mode_vals[s[1]] = 0;
			s[0] = (pdata->iface && pdata->iface->reset_mode) ?
			       pdata->iface->reset_mode(s[1]) : 0;
			break;
		case XIAOMI_SET_LONG_VALUE:
			if (s[2] >= 0 && s[2] <= XIAOMI_TOUCH_MAX_BUF_SIZE - 3 &&
			    pdata->iface && pdata->iface->set_mode_long_value)
				ret = pdata->iface->set_mode_long_value(s[1], s[2], &s[3]);
			break;
		default:
			ret = -EINVAL;
			break;
		}

		if (ret >= 0 && copy_to_user((void __user *)arg, s,
					     XIAOMI_TOUCH_MAX_BUF_SIZE * sizeof(int)))
			ret = -EFAULT;
		kfree(s);
	}

out_unlock:
	mutex_unlock(&pdata->lock);
	return ret;
}

static const struct file_operations xiaomi_touch_fops = {
	.owner = THIS_MODULE,
	.open = xiaomi_touch_open,
	.unlocked_ioctl = xiaomi_touch_ioctl,
	.compat_ioctl = xiaomi_touch_ioctl,
};

static struct miscdevice xiaomi_touch_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "xiaomi-touch",
	.fops = &xiaomi_touch_fops,
};

#define TOUCH_INT_ATTR_RW(_name, _field, _cb) \
static ssize_t _name##_show(struct device *dev, \
			    struct device_attribute *attr, char *buf) \
{ \
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev); \
	return sysfs_emit(buf, "%d\n", p ? READ_ONCE(p->_field) : 0); \
} \
static ssize_t _name##_store(struct device *dev, \
			     struct device_attribute *attr, \
			     const char *buf, size_t count) \
{ \
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev); \
	int val; \
	if (!p || kstrtoint(buf, 10, &val)) \
		return -EINVAL; \
	mutex_lock(&p->lock); \
	p->_field = val; \
	if (p->iface && p->iface->_cb) \
		p->iface->_cb(val); \
	mutex_unlock(&p->lock); \
	sysfs_notify(&dev->kobj, NULL, #_name); \
	return count; \
} \
static DEVICE_ATTR_RW(_name)

#define TOUCH_SIMPLE_INT_RW(_name, _field) \
static ssize_t _name##_show(struct device *dev, \
			    struct device_attribute *attr, char *buf) \
{ \
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev); \
	return sysfs_emit(buf, "%d\n", p ? READ_ONCE(p->_field) : 0); \
} \
static ssize_t _name##_store(struct device *dev, \
			     struct device_attribute *attr, \
			     const char *buf, size_t count) \
{ \
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev); \
	int val; \
	if (!p || kstrtoint(buf, 10, &val)) \
		return -EINVAL; \
	WRITE_ONCE(p->_field, val); \
	sysfs_notify(&dev->kobj, NULL, #_name); \
	return count; \
} \
static DEVICE_ATTR_RW(_name)

TOUCH_INT_ATTR_RW(palm_sensor, palm_sensor, palm_sensor_write);
TOUCH_INT_ATTR_RW(p_sensor, p_sensor, p_sensor_write);
TOUCH_SIMPLE_INT_RW(touch_dfs_test, touch_dfs_test);
TOUCH_SIMPLE_INT_RW(pen_connect_strategy, pen_connect_strategy);
TOUCH_SIMPLE_INT_RW(resolution_factor, resolution_factor);
TOUCH_SIMPLE_INT_RW(bump_sample_rate, bump_sample_rate);
TOUCH_SIMPLE_INT_RW(fod_press_status, fod_press_status);

static ssize_t panel_vendor_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev);
	const char *s = (p && p->iface && p->iface->panel_vendor) ?
			p->iface->panel_vendor : "csot";
	return sysfs_emit(buf, "%s\n", s);
}
static DEVICE_ATTR_RO(panel_vendor);

static ssize_t panel_color_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev);
	const char *s = (p && p->iface && p->iface->panel_color) ?
			p->iface->panel_color : "black";
	return sysfs_emit(buf, "%s\n", s);
}
static DEVICE_ATTR_RO(panel_color);

static ssize_t touch_vendor_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	struct xiaomi_touch_pdata *p = dev_get_drvdata(dev);
	const char *s = (p && p->iface && p->iface->touch_vendor) ?
			p->iface->touch_vendor : "novatek";
	return sysfs_emit(buf, "%s\n", s);
}
static DEVICE_ATTR_RO(touch_vendor);

static struct attribute *touch_dev_attrs[] = {
	&dev_attr_palm_sensor.attr,
	&dev_attr_p_sensor.attr,
	&dev_attr_touch_dfs_test.attr,
	&dev_attr_panel_vendor.attr,
	&dev_attr_panel_color.attr,
	&dev_attr_touch_vendor.attr,
	&dev_attr_pen_connect_strategy.attr,
	&dev_attr_resolution_factor.attr,
	&dev_attr_bump_sample_rate.attr,
	&dev_attr_fod_press_status.attr,
	NULL,
};

static const struct attribute_group touch_attr_group = {
	.attrs = touch_dev_attrs,
};

static int xiaomi_touch_probe(struct platform_device *pdev)
{
	struct xiaomi_touch_pdata *pdata;
	struct device_node *np = pdev->dev.of_node;
	int ret;

	if (!np)
		return -ENODEV;

	pdata = devm_kzalloc(&pdev->dev, sizeof(*pdata), GFP_KERNEL);
	if (!pdata)
		return -ENOMEM;

	ret = of_property_read_string(np, "touch,name", &pdata->name);
	if (ret)
		return ret;

	pdata->dev = &pdev->dev;
	pdata->resolution_factor = 10;
	pdata->mi_log_level = 1;
	mutex_init(&pdata->lock);
	platform_set_drvdata(pdev, pdata);

	ret = misc_register(&xiaomi_touch_misc);
	if (ret)
		return ret;

	pdata->input_dev = input_allocate_device();
	if (!pdata->input_dev) {
		ret = -ENOMEM;
		goto err_misc;
	}
	pdata->input_dev->name = "xiaomi-touch";
	pdata->input_dev->phys = "xiaomi-touch/input0";
	pdata->input_dev->id.bustype = BUS_VIRTUAL;
	set_bit(EV_SYN, pdata->input_dev->evbit);
	set_bit(EV_KEY, pdata->input_dev->evbit);
	set_bit(KEY_GOTO, pdata->input_dev->keybit);
	ret = input_register_device(pdata->input_dev);
	if (ret) {
		input_free_device(pdata->input_dev);
		goto err_misc;
	}

	pdata->touch_class = class_create("touch");
	if (IS_ERR(pdata->touch_class)) {
		ret = PTR_ERR(pdata->touch_class);
		goto err_input;
	}

	pdata->touch_dev = device_create(pdata->touch_class, NULL, 0, pdata,
					 "touch_dev");
	if (IS_ERR(pdata->touch_dev)) {
		ret = PTR_ERR(pdata->touch_dev);
		goto err_class;
	}

	ret = sysfs_create_group(&pdata->touch_dev->kobj, &touch_attr_group);
	if (ret)
		goto err_dev;

	pdata->proc_entry = proc_create_single("last_touch_events", 0444, NULL,
					       last_touch_events_show);

	g_touch_pdata = pdata;
	pr_info("xiaomi_touch: probed (%s): /dev/xiaomi-touch, /sys/class/touch/touch_dev, /proc/last_touch_events\n",
		pdata->name);
	return 0;

err_dev:
	device_unregister(pdata->touch_dev);
err_class:
	class_destroy(pdata->touch_class);
err_input:
	input_unregister_device(pdata->input_dev);
err_misc:
	misc_deregister(&xiaomi_touch_misc);
	return ret;
}

static void xiaomi_touch_remove(struct platform_device *pdev)
{
	struct xiaomi_touch_pdata *pdata = platform_get_drvdata(pdev);

	if (!pdata)
		return;
	g_touch_pdata = NULL;
	if (pdata->proc_entry)
		proc_remove(pdata->proc_entry);
	sysfs_remove_group(&pdata->touch_dev->kobj, &touch_attr_group);
	device_unregister(pdata->touch_dev);
	class_destroy(pdata->touch_class);
	input_unregister_device(pdata->input_dev);
	misc_deregister(&xiaomi_touch_misc);
}

static const struct of_device_id xiaomi_touch_of_match[] = {
	{ .compatible = "xiaomi-touch" },
	{}
};
MODULE_DEVICE_TABLE(of, xiaomi_touch_of_match);

static struct platform_driver xiaomi_touch_driver = {
	.probe = xiaomi_touch_probe,
	.remove = xiaomi_touch_remove,
	.driver = {
		.name = "xiaomi-touch",
		.of_match_table = xiaomi_touch_of_match,
	},
};
module_platform_driver(xiaomi_touch_driver);

MODULE_DESCRIPTION("Xiaomi touch feature interface for ACK 7.3");
MODULE_LICENSE("GPL");
