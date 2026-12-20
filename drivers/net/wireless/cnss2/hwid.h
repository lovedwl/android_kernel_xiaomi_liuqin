/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Minimal stand-in for Xiaomi's hwid.h (drivers/misc/hwid) which is not
 * published in the liuqin-t-oss tree.  cnss2 only uses it to pick the WLAN
 * BDF file name per hardware project/country; liuqin (Xiaomi Pad 6 Pro) is
 * project M81, global country.
 */
#ifndef _CNSS_HWID_H
#define _CNSS_HWID_H

#include <linux/types.h>

enum hw_country_version {
	CountryGlobal = 0,
	CountryJapan,
	CountryIndia,
};

enum hw_project_version {
	HARDWARE_PROJECT_L1 = 0,
	HARDWARE_PROJECT_L1A,
	HARDWARE_PROJECT_L2S,
	HARDWARE_PROJECT_L3S,
	HARDWARE_PROJECT_L2,
	HARDWARE_PROJECT_L3,
	HARDWARE_PROJECT_L10,
	HARDWARE_PROJECT_L12,
	HARDWARE_PROJECT_L18,
	HARDWARE_PROJECT_M11A,
	HARDWARE_PROJECT_M81,
};

static inline u32 get_hw_country_version(void)
{
	return CountryGlobal;
}

static inline u32 get_hw_version_platform(void)
{
	return HARDWARE_PROJECT_M81;
}

#endif /* _CNSS_HWID_H */
