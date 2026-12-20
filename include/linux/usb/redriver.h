/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2020-2021, The Linux Foundation. All rights reserved.
 */

#ifndef __LINUX_USB_REDRIVER_H
#define __LINUX_USB_REDRIVER_H

#ifdef CONFIG_USB_REDRIVER

int redriver_release_usb_lanes(struct device_node *node);
int redriver_notify_connect(struct device_node *node);
int redriver_notify_disconnect(struct device_node *node);
int redriver_orientation_get(struct device_node *node);
int redriver_gadget_pullup_enter(struct device_node *node, int is_on);
int redriver_gadget_pullup_exit(struct device_node *node, int is_on);
int redriver_powercycle(struct device_node *node);

#else

static inline int redriver_release_usb_lanes(struct device_node *node)
{
	return 0;
}

static inline int redriver_notify_connect(struct device_node *node)
{
	return 0;
}

static inline int redriver_notify_disconnect(struct device_node *node)
{
	return 0;
}

static inline int redriver_orientation_get(struct device_node *node)
{
	return -ENODEV;
}

static inline int redriver_gadget_pullup_enter(struct device_node *node,
						int is_on)
{
	return 0;
}

static inline int redriver_gadget_pullup_exit(struct device_node *node,
						int is_on)
{
	return 0;
}

static inline int redriver_powercycle(struct device_node *node)
{
	return 0;
}

#endif

/*
 * QCOM "redriver core" flavour of the redriver framework: a standalone core
 * module (redriver.ko) that chip drivers register with via usb_add_redriver().
 * Kept separate from the legacy redriver_*()/device_node API above so both
 * flavours can coexist in the tree (CONFIG_USB_REDRIVER_CORE).
 */
#if IS_ENABLED(CONFIG_USB_REDRIVER_CORE)
#include <linux/list.h>
#include <linux/device.h>
#include <linux/of.h>

/**
 * struct usb_redriver - present a redriver chip
 * @list: link all redriver chips
 * @of_node: redriver chip device tree node
 * @release_usb_lanes: put redriver into 2/4 lanes display mode
 * @notify_connect: cable connect
 * @notify_disconnect: cable disconnect
 * @get_orientation: report orientation to user if orientation source shared
 * @gadget_pullup_enter: operation when enter gadget pullup function
 * @gadget_pullup_exit: operation when exit gadget pullup function
 * @host_powercycle: workaround for host otg case
 * @unbind: change to default state when user unbind it
 * @has_orientation: provide orientation from chip driver or not
 * @bounded: bound to user or not
 */
struct usb_redriver {
	struct list_head list;
	struct device_node *of_node;

	int (*release_usb_lanes)(struct usb_redriver *ur, int ort, int num);
	int (*notify_connect)(struct usb_redriver *ur, int ort);
	int (*notify_disconnect)(struct usb_redriver *ur);
	int (*get_orientation)(struct usb_redriver *ur);
	int (*gadget_pullup_enter)(struct usb_redriver *ur, int is_on);
	int (*gadget_pullup_exit)(struct usb_redriver *ur, int is_on);
	int (*host_powercycle)(struct usb_redriver *ur);
	void (*unbind)(struct usb_redriver *ur);

	bool has_orientation;
	bool bounded;
};

int usb_add_redriver(struct usb_redriver *ur);
int usb_remove_redriver(struct usb_redriver *ur);
struct usb_redriver *usb_get_redriver_by_phandle(const struct device_node *np,
		const char *phandle_name, int index);
void usb_put_redriver(struct usb_redriver *ur);
void usb_redriver_release_lanes(struct usb_redriver *ur, int ort, int num);
void usb_redriver_notify_connect(struct usb_redriver *ur, int ort);
void usb_redriver_notify_disconnect(struct usb_redriver *ur);
int usb_redriver_get_orientation(struct usb_redriver *ur);
void usb_redriver_gadget_pullup_enter(struct usb_redriver *ur, int is_on);
void usb_redriver_gadget_pullup_exit(struct usb_redriver *ur, int is_on);
void usb_redriver_host_powercycle(struct usb_redriver *ur);
#endif /* CONFIG_USB_REDRIVER_CORE */

#endif /*__LINUX_USB_REDRIVER_H */
