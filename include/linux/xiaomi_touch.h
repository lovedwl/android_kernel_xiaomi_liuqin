/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __LINUX_XIAOMI_TOUCH_H
#define __LINUX_XIAOMI_TOUCH_H

#include <linux/types.h>
#include <linux/ioctl.h>

#define XIAOMI_TOUCH_MAX_BUF_SIZE	256

/* Stock HyperOS ioctl commands (_IO('T', 0..7)) */
enum xiaomi_touch_mode_cmd {
	XIAOMI_SET_CUR_VALUE = 0,
	XIAOMI_GET_CUR_VALUE,
	XIAOMI_GET_DEF_VALUE,
	XIAOMI_GET_MIN_VALUE,
	XIAOMI_GET_MAX_VALUE,
	XIAOMI_GET_MODE_VALUE,
	XIAOMI_RESET_MODE,
	XIAOMI_SET_LONG_VALUE,
};

/* LineageOS 24 ioctl payload (_IOW/_IOR('T', 0/1, struct xiaomi_touch_mode_request)) */
struct xiaomi_touch_mode_request {
	int mode;
	int value;
};

struct xiaomi_touch_interface {
	int (*set_mode_value)(int mode, int value);
	int (*set_mode_long_value)(int mode, int value_len, int *value);
	int (*get_mode_value)(int mode, int value_type);
	int (*get_mode_all)(int mode, int *value);
	int (*reset_mode)(int mode);
	int (*palm_sensor_write)(int value);
	int (*p_sensor_write)(int value);
	const char *panel_vendor;
	const char *panel_color;
	const char *touch_vendor;
};

#if IS_ENABLED(CONFIG_TOUCHSCREEN_XIAOMI_TOUCH)
int xiaomitouch_register_modedata(int touch_id,
				  struct xiaomi_touch_interface *data);
void last_touch_events_collect(int slot, int state);
int xiaomi_touch_mievent_report_int(int code, int value);
int xiaomi_touch_mievent_report_str(int code, const char *str);
#else
static inline int xiaomitouch_register_modedata(int touch_id,
				struct xiaomi_touch_interface *data)
{
	return 0;
}
static inline void last_touch_events_collect(int slot, int state) {}
static inline int xiaomi_touch_mievent_report_int(int code, int value) { return 0; }
static inline int xiaomi_touch_mievent_report_str(int code, const char *str) { return 0; }
#endif

#endif /* __LINUX_XIAOMI_TOUCH_H */
