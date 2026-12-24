/* SPDX-License-Identifier: GPL-2.0-only */
/* 6.12 compat: of_gpio_count()/of_get_gpio() were removed from of_gpio.h */
#ifndef _CAM_OF_GPIO_COMPAT_H
#define _CAM_OF_GPIO_COMPAT_H

#include <linux/of.h>
#include <linux/of_gpio.h>

static inline int of_gpio_count(struct device_node *np)
{
	return of_count_phandle_with_args(np, "gpios", "#gpio-cells");
}

static inline int of_get_gpio(struct device_node *np, int index)
{
	return of_get_named_gpio(np, "gpios", index);
}

#endif
