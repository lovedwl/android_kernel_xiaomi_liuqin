// SPDX-License-Identifier: GPL-2.0-only
/*
 * 6.12 compat for the vendor Qualcomm clock helpers used by the ported
 * kgsl driver.  The real implementations live in the vendor clk-regmap
 * core (clock retention flags / register dumps) which is not part of the
 * mainline clock framework, so the retention flags become no-ops and the
 * dumps just log.
 */
#include <linux/clk.h>
#include <linux/clk/qcom.h>
#include <linux/module.h>
#include <linux/regulator/consumer.h>

int qcom_clk_get_voltage(struct clk *clk, unsigned long rate)
{
	return 0;
}
EXPORT_SYMBOL(qcom_clk_get_voltage);

int qcom_clk_set_flags(struct clk *clk, unsigned long flags)
{
	return 0;
}
EXPORT_SYMBOL(qcom_clk_set_flags);

void qcom_clk_dump(struct clk *clk, struct regulator *regulator, bool calltrace)
{
	pr_debug("%s: stub\n", __func__);
}
EXPORT_SYMBOL(qcom_clk_dump);

void qcom_clk_bulk_dump(int num_clks, struct clk_bulk_data *clks,
			struct regulator *regulator, bool calltrace)
{
}
EXPORT_SYMBOL(qcom_clk_bulk_dump);
