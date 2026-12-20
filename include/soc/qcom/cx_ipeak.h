/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Stub for Qualcomm's cx_ipeak (CX IPEAK) driver interface.  The vendor
 * driver (drivers/misc/cx_ipeak.c) is not ported yet; registration always
 * succeeds and votes are no-ops.
 */
#ifndef _SOC_QCOM_CX_IPEAK_H
#define _SOC_QCOM_CX_IPEAK_H

#include <linux/of.h>
#include <linux/types.h>

struct cx_ipeak_client;

static inline struct cx_ipeak_client *
cx_ipeak_register(struct device_node *np, const char *name)
{
	return (struct cx_ipeak_client *)np;
}

static inline int cx_ipeak_update(struct cx_ipeak_client *client, bool enable)
{
	return 0;
}

#endif /* _SOC_QCOM_CX_IPEAK_H */
