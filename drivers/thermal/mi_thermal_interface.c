// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi thermal sysfs interface (/sys/class/thermal/thermal_message and
 * /sys/class/thermal/power_save) reconstructed from liuqin stock
 * mi_thermal_interface.ko for ACK 7.3.
 */
#include <linux/cpufreq.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/pm_qos.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/soc/qcom/panel_event_notifier.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>
#include <drm/drm_panel.h>

#define MI_THERM_STR_MAX	128
#define SCREEN_CHECK_DELAY_MS	1250
#define SCREEN_CHECK_MAX_RETRY	60

struct mi_cpu_qos {
	struct list_head node;
	struct cpufreq_policy *policy;
	struct freq_qos_request req;
	unsigned int cpu;
	unsigned int cur_limit;
};

static struct device *mi_therm_msg_dev;
static struct device *mi_power_save_dev;
static DEFINE_MUTEX(mi_therm_lock);
static LIST_HEAD(mi_cpu_qos_list);

static struct delayed_work screen_state_dw;
static int screen_retry_cnt;
static void *panel_notifier_cookie;
static struct notifier_block psy_nb;
static bool psy_nb_registered;

static const char *mi_board_sensor = "invalid";
static int mi_screen_state = 1;
static int mi_usb_online;
static int mi_sconfig;
static int mi_temp_state;
static int mi_balance_mode;
static int mi_modem_limit;
static int mi_wifi_limit;
static int mi_flash_state;
static int mi_thermal_max_brightness;
static int mi_market_download_limit;
static int mi_poor_modem_limit;
static int mi_cpu_nolimit_temp;
static int mi_modem_rate;
static int mi_modem_level;
static int mi_charger_temp;
static int mi_powersave_mode;
static int mi_power_level;

static char mi_boost[MI_THERM_STR_MAX];
static char mi_board_sensor_temp[MI_THERM_STR_MAX];
static char mi_board_sensor_second_temp[MI_THERM_STR_MAX];
static char mi_board_sensor_other_temp[MI_THERM_STR_MAX];
static char mi_board_sensor_temp_comp[MI_THERM_STR_MAX];
static char mi_ambient_sensor[MI_THERM_STR_MAX];
static char mi_ambient_sensor_temp[MI_THERM_STR_MAX];
static char mi_cpu_limits_str[MI_THERM_STR_MAX];

#define MI_INT_ATTR_RW(_name, _var) \
static ssize_t _name##_show(struct device *dev, \
			    struct device_attribute *attr, char *buf) \
{ \
	return sysfs_emit(buf, "%d\n", READ_ONCE(_var)); \
} \
static ssize_t _name##_store(struct device *dev, \
			     struct device_attribute *attr, \
			     const char *buf, size_t count) \
{ \
	int val; \
	if (kstrtoint(buf, 10, &val)) \
		return -EINVAL; \
	WRITE_ONCE(_var, val); \
	sysfs_notify(&dev->kobj, NULL, #_name); \
	return count; \
} \
static DEVICE_ATTR_RW(_name)

#define MI_STR_ATTR_RW(_name, _buf) \
static ssize_t _name##_show(struct device *dev, \
			    struct device_attribute *attr, char *buf) \
{ \
	ssize_t ret; \
	mutex_lock(&mi_therm_lock); \
	ret = sysfs_emit(buf, "%s", _buf); \
	mutex_unlock(&mi_therm_lock); \
	return ret; \
} \
static ssize_t _name##_store(struct device *dev, \
			     struct device_attribute *attr, \
			     const char *buf, size_t count) \
{ \
	size_t n = min_t(size_t, count, sizeof(_buf) - 1); \
	mutex_lock(&mi_therm_lock); \
	snprintf(_buf, sizeof(_buf), "%.*s", (int)n, buf); \
	mutex_unlock(&mi_therm_lock); \
	sysfs_notify(&dev->kobj, NULL, #_name); \
	return count; \
} \
static DEVICE_ATTR_RW(_name)

MI_INT_ATTR_RW(temp_state, mi_temp_state);
MI_INT_ATTR_RW(sconfig, mi_sconfig);
MI_INT_ATTR_RW(balance_mode, mi_balance_mode);
MI_INT_ATTR_RW(modem_limit, mi_modem_limit);
MI_INT_ATTR_RW(wifi_limit, mi_wifi_limit);
MI_INT_ATTR_RW(flash_state, mi_flash_state);
MI_INT_ATTR_RW(thermal_max_brightness, mi_thermal_max_brightness);
MI_INT_ATTR_RW(market_download_limit, mi_market_download_limit);
MI_INT_ATTR_RW(poor_modem_limit, mi_poor_modem_limit);
MI_INT_ATTR_RW(cpu_nolimit_temp, mi_cpu_nolimit_temp);
MI_INT_ATTR_RW(modem_rate, mi_modem_rate);
MI_INT_ATTR_RW(modem_level, mi_modem_level);
MI_INT_ATTR_RW(charger_temp, mi_charger_temp);
MI_INT_ATTR_RW(powersave_mode, mi_powersave_mode);
MI_INT_ATTR_RW(power_level, mi_power_level);

MI_STR_ATTR_RW(boost, mi_boost);
MI_STR_ATTR_RW(board_sensor_temp, mi_board_sensor_temp);
MI_STR_ATTR_RW(board_sensor_second_temp, mi_board_sensor_second_temp);
MI_STR_ATTR_RW(board_sensor_other_temp, mi_board_sensor_other_temp);
MI_STR_ATTR_RW(board_sensor_temp_comp, mi_board_sensor_temp_comp);
MI_STR_ATTR_RW(ambient_sensor, mi_ambient_sensor);
MI_STR_ATTR_RW(ambient_sensor_temp, mi_ambient_sensor_temp);

static ssize_t board_sensor_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n", mi_board_sensor ? mi_board_sensor : "invalid");
}
static DEVICE_ATTR_RO(board_sensor);

static ssize_t screen_state_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(mi_screen_state));
}
static DEVICE_ATTR_RO(screen_state);

static ssize_t usb_online_show(struct device *dev,
			       struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(mi_usb_online));
}
static DEVICE_ATTR_RO(usb_online);

static ssize_t cpu_limits_show(struct device *dev,
			       struct device_attribute *attr, char *buf)
{
	ssize_t ret;

	mutex_lock(&mi_therm_lock);
	ret = sysfs_emit(buf, "%s\n", mi_cpu_limits_str);
	mutex_unlock(&mi_therm_lock);
	return ret;
}

static void mi_init_cpu_qos_locked(void)
{
	unsigned int cpu;

	if (!list_empty(&mi_cpu_qos_list))
		return;

	for_each_possible_cpu(cpu) {
		struct cpufreq_policy *policy;
		struct mi_cpu_qos *entry;
		bool seen = false;

		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			continue;

		list_for_each_entry(entry, &mi_cpu_qos_list, node) {
			if (entry->policy == policy) {
				seen = true;
				break;
			}
		}
		if (seen) {
			cpufreq_cpu_put(policy);
			continue;
		}

		entry = kzalloc(sizeof(*entry), GFP_KERNEL);
		if (!entry) {
			cpufreq_cpu_put(policy);
			continue;
		}
		entry->policy = policy;
		entry->cpu = policy->cpu;
		entry->cur_limit = FREQ_QOS_MAX_DEFAULT_VALUE;
		if (freq_qos_add_request(&policy->constraints, &entry->req,
					 FREQ_QOS_MAX,
					 FREQ_QOS_MAX_DEFAULT_VALUE) < 0) {
			cpufreq_cpu_put(policy);
			kfree(entry);
			continue;
		}
		list_add_tail(&entry->node, &mi_cpu_qos_list);
	}
}

static ssize_t cpu_limits_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	unsigned int cpu, freq;
	struct mi_cpu_qos *entry;
	size_t n = min_t(size_t, count, sizeof(mi_cpu_limits_str) - 1);

	if (sscanf(buf, "cpu%u %u", &cpu, &freq) != 2)
		return -EINVAL;

	mutex_lock(&mi_therm_lock);
	mi_init_cpu_qos_locked();
	snprintf(mi_cpu_limits_str, sizeof(mi_cpu_limits_str), "%.*s", (int)n, buf);

	list_for_each_entry(entry, &mi_cpu_qos_list, node) {
		if (!cpumask_test_cpu(cpu, entry->policy->related_cpus))
			continue;
		if (freq == 0 || freq >= entry->policy->cpuinfo.max_freq)
			freq = FREQ_QOS_MAX_DEFAULT_VALUE;
		if (entry->cur_limit != freq) {
			freq_qos_update_request(&entry->req, freq);
			entry->cur_limit = freq;
		}
		break;
	}
	mutex_unlock(&mi_therm_lock);
	return count;
}
static DEVICE_ATTR_RW(cpu_limits);

/* All 24 stock attributes under /sys/class/thermal/thermal_message */
static struct attribute *mi_therm_msg_attrs[] = {
	&dev_attr_temp_state.attr,
	&dev_attr_cpu_limits.attr,
	&dev_attr_sconfig.attr,
	&dev_attr_screen_state.attr,
	&dev_attr_boost.attr,
	&dev_attr_board_sensor.attr,
	&dev_attr_board_sensor_temp.attr,
	&dev_attr_board_sensor_second_temp.attr,
	&dev_attr_board_sensor_other_temp.attr,
	&dev_attr_balance_mode.attr,
	&dev_attr_modem_limit.attr,
	&dev_attr_wifi_limit.attr,
	&dev_attr_flash_state.attr,
	&dev_attr_thermal_max_brightness.attr,
	&dev_attr_market_download_limit.attr,
	&dev_attr_board_sensor_temp_comp.attr,
	&dev_attr_poor_modem_limit.attr,
	&dev_attr_cpu_nolimit_temp.attr,
	&dev_attr_modem_rate.attr,
	&dev_attr_modem_level.attr,
	&dev_attr_ambient_sensor.attr,
	&dev_attr_ambient_sensor_temp.attr,
	&dev_attr_charger_temp.attr,
	&dev_attr_usb_online.attr,
	NULL,
};

static const struct attribute_group mi_therm_msg_group = {
	.attrs = mi_therm_msg_attrs,
};

/* Both stock attributes under /sys/class/thermal/power_save */
static struct attribute *mi_power_save_attrs[] = {
	&dev_attr_powersave_mode.attr,
	&dev_attr_power_level.attr,
	NULL,
};

static const struct attribute_group mi_power_save_group = {
	.attrs = mi_power_save_attrs,
};

static void mi_panel_event_cb(enum panel_event_notifier_tag tag,
			      struct panel_event_notification *notif,
			      void *pvt_data)
{
	int new_state;

	if (!notif)
		return;

	switch (notif->notif_type) {
	case DRM_PANEL_EVENT_UNBLANK:
		new_state = 1;
		break;
	case DRM_PANEL_EVENT_BLANK:
	case DRM_PANEL_EVENT_BLANK_LP:
		new_state = 0;
		break;
	default:
		return;
	}

	if (READ_ONCE(mi_screen_state) != new_state) {
		WRITE_ONCE(mi_screen_state, new_state);
		if (mi_therm_msg_dev)
			sysfs_notify(&mi_therm_msg_dev->kobj, NULL, "screen_state");
	}
}

static void mi_screen_state_check(struct work_struct *work)
{
	struct device_node *np, *panel_np;
	struct drm_panel *panel;
	int i, count;

	np = of_find_node_by_name(NULL, "thermal-screen");
	if (!np)
		return;

	count = of_count_phandle_with_args(np, "panel", NULL);
	for (i = 0; i < count; i++) {
		panel_np = of_parse_phandle(np, "panel", i);
		if (!panel_np)
			continue;
		panel = of_drm_find_panel(panel_np);
		of_node_put(panel_np);
		if (!IS_ERR(panel)) {
			panel_notifier_cookie = panel_event_notifier_register(
				PANEL_EVENT_NOTIFICATION_PRIMARY,
				PANEL_EVENT_NOTIFIER_CLIENT_THERMAL,
				panel, mi_panel_event_cb, NULL);
			if (IS_ERR(panel_notifier_cookie))
				panel_notifier_cookie = NULL;
			of_node_put(np);
			return;
		}
	}
	of_node_put(np);

	if (++screen_retry_cnt < SCREEN_CHECK_MAX_RETRY)
		schedule_delayed_work(&screen_state_dw,
				      msecs_to_jiffies(SCREEN_CHECK_DELAY_MS));
}

static int mi_psy_notifier_cb(struct notifier_block *nb,
			      unsigned long evt, void *ptr)
{
	struct power_supply *psy = ptr;
	union power_supply_propval val = { 0 };

	if (evt != PSY_EVENT_PROP_CHANGED || !psy || !psy->desc)
		return NOTIFY_OK;

	if (psy->desc->type != POWER_SUPPLY_TYPE_USB &&
	    psy->desc->type != POWER_SUPPLY_TYPE_USB_PD &&
	    strcmp(psy->desc->name, "usb") != 0)
		return NOTIFY_OK;

	if (!power_supply_get_property(psy, POWER_SUPPLY_PROP_ONLINE, &val)) {
		int online = val.intval ? 1 : 0;

		if (READ_ONCE(mi_usb_online) != online) {
			WRITE_ONCE(mi_usb_online, online);
			if (mi_therm_msg_dev)
				sysfs_notify(&mi_therm_msg_dev->kobj, NULL,
					     "usb_online");
		}
	}
	return NOTIFY_OK;
}

static int __init mi_thermal_interface_init(void)
{
	const struct class *tclass;
	struct device_node *np;
	int ret;

	tclass = thermal_get_class();
	if (!tclass) {
		pr_err("mi_thermal_interface: thermal class unavailable\n");
		return -ENODEV;
	}

	np = of_find_node_by_name(NULL, "thermal-message");
	if (np) {
		const char *sensor = NULL;

		if (!of_property_read_string(np, "board-sensor", &sensor) && sensor)
			mi_board_sensor = kstrdup(sensor, GFP_KERNEL) ?: "invalid";
		of_node_put(np);
	}

	mi_therm_msg_dev = device_create(tclass, NULL, 0, NULL, "thermal_message");
	if (IS_ERR(mi_therm_msg_dev)) {
		ret = PTR_ERR(mi_therm_msg_dev);
		mi_therm_msg_dev = NULL;
		return ret;
	}

	ret = sysfs_create_group(&mi_therm_msg_dev->kobj, &mi_therm_msg_group);
	if (ret) {
		device_unregister(mi_therm_msg_dev);
		mi_therm_msg_dev = NULL;
		return ret;
	}

	mi_power_save_dev = device_create(tclass, NULL, 0, NULL, "power_save");
	if (IS_ERR(mi_power_save_dev)) {
		ret = PTR_ERR(mi_power_save_dev);
		mi_power_save_dev = NULL;
		sysfs_remove_group(&mi_therm_msg_dev->kobj, &mi_therm_msg_group);
		device_unregister(mi_therm_msg_dev);
		mi_therm_msg_dev = NULL;
		return ret;
	}

	ret = sysfs_create_group(&mi_power_save_dev->kobj, &mi_power_save_group);
	if (ret) {
		device_unregister(mi_power_save_dev);
		mi_power_save_dev = NULL;
		sysfs_remove_group(&mi_therm_msg_dev->kobj, &mi_therm_msg_group);
		device_unregister(mi_therm_msg_dev);
		mi_therm_msg_dev = NULL;
		return ret;
	}

	psy_nb.notifier_call = mi_psy_notifier_cb;
	if (!power_supply_reg_notifier(&psy_nb))
		psy_nb_registered = true;

	INIT_DELAYED_WORK(&screen_state_dw, mi_screen_state_check);
	schedule_delayed_work(&screen_state_dw,
			      msecs_to_jiffies(SCREEN_CHECK_DELAY_MS));

	pr_info("mi_thermal_interface: registered thermal_message (24 attrs) & power_save (2 attrs)\n");
	return 0;
}
late_initcall(mi_thermal_interface_init);

MODULE_DESCRIPTION("Xiaomi thermal sysfs interface for ACK 7.3");
MODULE_LICENSE("GPL");
