// SPDX-License-Identifier: GPL-2.0-only
/*
 * Backlight driver for the Kinetic KTZ8866
 *
 * Copyright (C) 2022, 2023 Jianhua Lu <lujianhua000@gmail.com>
 */

#include <linux/backlight.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>

#include "ktz8866_bl_remap.h"

#define DEFAULT_BRIGHTNESS 1500
#define MAX_BRIGHTNESS 4095
#define REG_MAX 0x15

/* reg */
#define DEVICE_ID 0x01
#define BL_CFG1 0x02
#define BL_CFG2 0x03
#define BL_BRT_LSB 0x04
#define BL_BRT_MSB 0x05
#define BL_EN 0x08
#define LCD_BIAS_CFG1 0x09
#define LCD_BIAS_CFG2 0x0A
#define LCD_BIAS_CFG3 0x0B
#define LCD_BOOST_CFG 0x0C
#define OUTP_CFG 0x0D
#define OUTN_CFG 0x0E
#define FLAG 0x0F
#define BL_OPTION1 0x10
#define BL_OPTION2 0x11
#define PWM2DIG_LSBs 0x12
#define PWM2DIG_MSBs 0x13
#define BL_DIMMING 0x14
#define PWM_RAMP_TIME 0x15

/* definition */
#define LCD_BIAS_EN 0x9F
#define PWM_HYST 0x5

struct ktz8866 {
	struct i2c_client *client;
	struct regmap *regmap;
	bool led_on;
	struct gpio_desc *enable_gpio;
};

static const struct regmap_config ktz8866_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = REG_MAX,
};

static int ktz8866_write(struct ktz8866 *ktz, unsigned int reg,
			 unsigned int val)
{
	return regmap_write(ktz->regmap, reg, val);
}

static int ktz8866_backlight_update_status(struct backlight_device *backlight_dev)
{
	struct ktz8866 *ktz = bl_get_data(backlight_dev);
	unsigned int brightness = backlight_get_brightness(backlight_dev);
	unsigned int level;

	if (brightness > 4095) {
		pr_err("ktz8866 backlight out of 4095 too large!!!\n");
		return 0;
	}

	/* Xiaomi stock ktz8866_backlight_update_status @0x17d438:
	 * 0..2047 -> 0..1700 linear; 2048..4095 -> 1700..2047 linear part 2;
	 * then the mi_bl_level_remap[] exponential table.
	 */
	if (brightness > 2047)
		level = ((1700 ^ 0x7FF) * (brightness - 2048)) / 2047 + 1700;
	else
		level = 1700 * brightness / 2047;
	if (level >= 2047)
		level = 2047;
	level = mi_bl_level_remap[level];

	if (level >= 1 && !ktz->led_on) {
		ktz8866_write(ktz, BL_EN, 0x7f);
		ktz->led_on = true;
	} else if (!level && ktz->led_on) {
		ktz8866_write(ktz, BL_EN, 0x1f);
		usleep_range(10000, 10010);
		ktz->led_on = false;
	}

	/* Set brightness */
	ktz8866_write(ktz, BL_BRT_LSB, level & 0x7);
	ktz8866_write(ktz, BL_BRT_MSB, (level >> 3) & 0xFF);

	return 0;
}

static const struct backlight_ops ktz8866_backlight_ops = {
	.options = BL_CORE_SUSPENDRESUME,
	.update_status = ktz8866_backlight_update_status,
};

/*
 * liuqin: Xiaomi's vendor HWC (libsdmcore) switches its brightness updates
 * to /sys/class/mi_display/disp-DSI-<n>/{brightness_clone,max_brightness_clone}
 * once the display has been through Doze; on stock that class is provided by
 * Xiaomi's out-of-tree display code.  Without it HWC only logs "Failed to
 * open node = /sys/class/mi_display/disp-DSI-0/brightness_clone" and the
 * panel stays dark after a screen-off/screen-on cycle (power key wake).
 * Export this same ktz8866 backlight device under that name so HWC keeps
 * driving the panel.
 */
static struct class *mi_display_class;
static struct backlight_device *mi_display_bl;
static int mi_clone_brightness = -1;
static DEFINE_MUTEX(mi_display_lock);

static ssize_t brightness_clone_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	ssize_t ret;

	mutex_lock(&mi_display_lock);
	if (!mi_display_bl)
		ret = -ENODEV;
	else
		ret = sysfs_emit(buf, "%d\n",
				 mi_clone_brightness >= 0 ?
				 mi_clone_brightness :
				 mi_display_bl->props.brightness);
	mutex_unlock(&mi_display_lock);

	return ret;
}

static ssize_t brightness_clone_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	int val, ret;

	ret = kstrtoint(buf, 10, &val);
	if (ret)
		return ret;

	mutex_lock(&mi_display_lock);
	if (!mi_display_bl) {
		ret = -ENODEV;
		goto out_unlock;
	}

	val = clamp(val, 0, (int)mi_display_bl->props.max_brightness);
	ret = backlight_device_set_brightness(mi_display_bl, val);
	if (ret)
		goto out_unlock;

	mi_clone_brightness = val;
	ret = count;
out_unlock:
	mutex_unlock(&mi_display_lock);
	if (ret > 0)
		sysfs_notify(&dev->kobj, NULL, "brightness_clone");
	return ret;
}

static ssize_t max_brightness_clone_show(struct device *dev,
					 struct device_attribute *attr, char *buf)
{
	ssize_t ret;

	mutex_lock(&mi_display_lock);
	if (!mi_display_bl)
		ret = -ENODEV;
	else
		ret = sysfs_emit(buf, "%d\n",
				 mi_display_bl->props.max_brightness);
	mutex_unlock(&mi_display_lock);

	return ret;
}

/*
 * 0664: sysfs rejects world-writable attributes outright ("Invalid
 * permissions"), and vendor HWC runs as uid/gid system, which ueventd gives
 * these nodes via its mi_display rules.
 */
static struct device_attribute dev_attr_brightness_clone =
	__ATTR(brightness_clone, 0664, brightness_clone_show, brightness_clone_store);
static DEVICE_ATTR_RO(max_brightness_clone);

/*
 * Xiaomi mi_display sysfs node: HWCSession::PanelCalibrationCheck opens
 * /sys/class/mi_display/disp-DSI-0/wp_info; missing node logs
 * "open ... wp_info file error".  Stock mi_dsi_display_read_wp_info()
 * returns an empty (zero-init) oled_wp_info_str followed by a newline.
 */
static ssize_t wp_info_show(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "\n");
}
static DEVICE_ATTR_RO(wp_info);

static struct attribute *mi_display_attrs[] = {
	&dev_attr_brightness_clone.attr,
	&dev_attr_max_brightness_clone.attr,
	&dev_attr_wp_info.attr,
	NULL,
};

static const struct attribute_group mi_display_attr_group = {
	.attrs = mi_display_attrs,
};

static const struct attribute_group *mi_display_attr_groups[] = {
	&mi_display_attr_group,
	NULL,
};

static struct device *mi_display_dev;

static int mi_display_register(struct backlight_device *bl)
{
	struct device *dev;

	mi_display_class = class_create("mi_display");
	if (IS_ERR(mi_display_class)) {
		int ret = PTR_ERR(mi_display_class);

		mi_display_class = NULL;
		return ret;
	}

	dev = device_create_with_groups(mi_display_class, NULL, 0, NULL,
					mi_display_attr_groups, "disp-DSI-0");
	if (IS_ERR(dev)) {
		int ret = PTR_ERR(dev);

		class_destroy(mi_display_class);
		mi_display_class = NULL;
		return ret;
	}

	mi_display_dev = dev;

	mutex_lock(&mi_display_lock);
	mi_display_bl = bl;
	mutex_unlock(&mi_display_lock);

	return 0;
}

static void mi_display_unregister(void)
{
	mutex_lock(&mi_display_lock);
	mi_display_bl = NULL;
	mutex_unlock(&mi_display_lock);

	if (mi_display_dev) {
		device_destroy(mi_display_class, 0);
		mi_display_dev = NULL;
	}

	if (mi_display_class) {
		class_destroy(mi_display_class);
		mi_display_class = NULL;
	}
}

static void ktz8866_init(struct ktz8866 *ktz)
{
	unsigned int val = 0;

	if (!of_property_read_u32(ktz->client->dev.of_node, "current-num-sinks", &val))
		ktz8866_write(ktz, BL_EN, BIT(val) - 1);
	else
		/* Enable all 6 current sinks if the number of current sinks isn't specified. */
		ktz8866_write(ktz, BL_EN, BIT(6) - 1);

	if (!of_property_read_u32(ktz->client->dev.of_node, "kinetic,current-ramp-delay-ms", &val)) {
		if (val <= 128)
			ktz8866_write(ktz, BL_CFG2, BIT(7) | (ilog2(val) << 3) | PWM_HYST);
		else
			ktz8866_write(ktz, BL_CFG2, BIT(7) | ((5 + val / 64) << 3) | PWM_HYST);
	}

	if (!of_property_read_u32(ktz->client->dev.of_node, "kinetic,led-enable-ramp-delay-ms", &val)) {
		if (val == 0)
			ktz8866_write(ktz, BL_DIMMING, 0);
		else {
			unsigned int ramp_off_time = ilog2(val) + 1;
			unsigned int ramp_on_time = ramp_off_time << 4;
			ktz8866_write(ktz, BL_DIMMING, ramp_on_time | ramp_off_time);
		}
	}

	if (of_property_read_bool(ktz->client->dev.of_node, "kinetic,enable-lcd-bias"))
		ktz8866_write(ktz, LCD_BIAS_CFG1, LCD_BIAS_EN);
}

static int ktz8866_probe(struct i2c_client *client)
{
	struct backlight_device *backlight_dev;
	struct backlight_properties props;
	struct ktz8866 *ktz;
	int ret = 0;

	ktz = devm_kzalloc(&client->dev, sizeof(*ktz), GFP_KERNEL);
	if (!ktz)
		return -ENOMEM;

	ktz->client = client;
	ktz->regmap = devm_regmap_init_i2c(client, &ktz8866_regmap_config);
	if (IS_ERR(ktz->regmap))
		return dev_err_probe(&client->dev, PTR_ERR(ktz->regmap), "failed to init regmap\n");

	ret = devm_regulator_get_enable(&client->dev, "vddpos");
	if (ret)
		return dev_err_probe(&client->dev, ret, "get regulator vddpos failed\n");
	ret = devm_regulator_get_enable(&client->dev, "vddneg");
	if (ret)
		return dev_err_probe(&client->dev, ret, "get regulator vddneg failed\n");

	ktz->enable_gpio = devm_gpiod_get_optional(&client->dev, "enable", GPIOD_OUT_HIGH);
	if (IS_ERR(ktz->enable_gpio))
		return PTR_ERR(ktz->enable_gpio);

	memset(&props, 0, sizeof(props));
	props.type = BACKLIGHT_RAW;
	props.max_brightness = MAX_BRIGHTNESS;
	props.brightness = DEFAULT_BRIGHTNESS;
	props.scale = BACKLIGHT_SCALE_LINEAR;

	backlight_dev = devm_backlight_device_register(&client->dev, "ktz8866-backlight",
					&client->dev, ktz, &ktz8866_backlight_ops, &props);
	if (IS_ERR(backlight_dev))
		return dev_err_probe(&client->dev, PTR_ERR(backlight_dev),
				"failed to register backlight device\n");

	ktz8866_init(ktz);

	i2c_set_clientdata(client, backlight_dev);
	backlight_update_status(backlight_dev);

	ret = mi_display_register(backlight_dev);
	if (ret)
		dev_warn(&client->dev,
			 "failed to export mi_display brightness clone: %d\n",
			 ret);

	return 0;
}

static void ktz8866_remove(struct i2c_client *client)
{
	struct backlight_device *backlight_dev = i2c_get_clientdata(client);

	mi_display_unregister();
	backlight_dev->props.brightness = 0;
	backlight_update_status(backlight_dev);
}

static const struct i2c_device_id ktz8866_ids[] = {
	{ .name = "ktz8866" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ktz8866_ids);

static const struct of_device_id ktz8866_match_table[] = {
	{
		.compatible = "kinetic,ktz8866",
	},
	{},
};
MODULE_DEVICE_TABLE(of, ktz8866_match_table);

static struct i2c_driver ktz8866_driver = {
	.driver = {
		.name = "ktz8866",
		.of_match_table = ktz8866_match_table,
	},
	.probe = ktz8866_probe,
	.remove = ktz8866_remove,
	.id_table = ktz8866_ids,
};

module_i2c_driver(ktz8866_driver);

MODULE_DESCRIPTION("Kinetic KTZ8866 Backlight Driver");
MODULE_AUTHOR("Jianhua Lu <lujianhua000@gmail.com>");
MODULE_LICENSE("GPL");
