/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2018-2021, The Linux Foundation. All rights reserved.
 */

#ifndef __LINUX_PWM_QTI_LPG_H
#define __LINUX_PWM_QTI_LPG_H

#include <linux/bits.h>
#include <linux/pwm.h>

/*
 * Vendor PWM framework used to carry an output type in struct pwm_state.
 * Upstream 6.12 dropped it, so the QTI LPG driver exports it out of band.
 */
enum qti_pwm_output_type {
	QTI_PWM_OUTPUT_FIXED		= BIT(0),
	QTI_PWM_OUTPUT_MODULATED	= BIT(1),
};

#if IS_ENABLED(CONFIG_PWM_QTI_LPG)
int qti_lpg_pwm_set_output_type(struct pwm_device *pwm,
				enum qti_pwm_output_type output_type);
int qti_lpg_pwm_output_type_supported(struct pwm_device *pwm);
#else
static inline int
qti_lpg_pwm_set_output_type(struct pwm_device *pwm,
			    enum qti_pwm_output_type output_type)
{
	return -EOPNOTSUPP;
}

static inline int qti_lpg_pwm_output_type_supported(struct pwm_device *pwm)
{
	return 0;
}
#endif

#endif /* __LINUX_PWM_QTI_LPG_H */
