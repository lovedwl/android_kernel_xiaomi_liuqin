// SPDX-License-Identifier: GPL-2.0-only
/*
 * 32-bit compat ioctl stub for the 6.12 port.
 * The original 5.10 code used copy_in_user()/compat_alloc_user_space(),
 * both removed from mainline. 32-bit TEE clients do not exist on this
 * device, so return -ENOTTY until a proper implementation is written.
 */
#include <linux/compat.h>
#include <linux/fs.h>
#include <linux/qseecom.h>
#include "compat_qseecom.h"

long compat_qseecom_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	return -ENOTTY;
}
