// SPDX-License-Identifier: GPL-2.0-only
/*
 * Weak fallbacks for vendor symbols whose providers are separate vendor
 * modules that are not ported yet:
 *   - msm-mmrm      -> mmrm_client_register()
 *   - qcom-iommu-util -> qcom_iommu_sid_switch()
 * They keep the display stack linkable; being weak, a real implementation
 * overrides them once the provider module is ported.
 */
#include <linux/module.h>
#include <linux/device.h>
#include <linux/soc/qcom/msm_mmrm.h>
#include <linux/qcom-iommu-util.h>

struct mmrm_client *__weak mmrm_client_register(struct mmrm_client_desc *desc)
{
	return NULL;
}

int __weak mmrm_client_deregister(struct mmrm_client *client)
{
	return -EOPNOTSUPP;
}

int __weak mmrm_client_set_value(struct mmrm_client *client,
				 struct mmrm_client_data *client_data,
				 unsigned long val)
{
	return -EOPNOTSUPP;
}

int __weak qcom_iommu_sid_switch(struct device *dev,
				 enum sid_switch_direction dir)
{
	return 0;
}

int __weak spmi_pmic_arb_map_address(struct device *dev, u32 addr,
				     struct resource *res)
{
	return -ENODEV;
}
