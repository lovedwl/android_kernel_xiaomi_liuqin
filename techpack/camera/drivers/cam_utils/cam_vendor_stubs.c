// SPDX-License-Identifier: GPL-2.0-only
/*
 * 6.12: weak fallbacks for vendor symbols whose providers are separate
 * vendor modules that are not available yet:
 *   - msm-mmrm        -> mmrm_client_* (camera MMRM clock scaling)
 *   - qcom-iommu-util -> qcom_iommu_get_fault_ids()
 * Being weak, a real implementation overrides them once the providers are
 * ported.  With these stubs MMRM scaling is reported unsupported and the
 * camera stack falls back to direct clock/ICC votes.
 */
#include <linux/module.h>
#include <linux/device.h>
#include <linux/iommu.h>
#include <linux/soc/qcom/msm_mmrm.h>
#include <linux/qcom-iommu-util.h>

bool __weak mmrm_client_check_scaling_supported(enum mmrm_client_type client_type,
						u32 client_domain)
{
	return false;
}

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

int __weak mmrm_client_set_value_in_range(struct mmrm_client *client,
					  struct mmrm_client_data *client_data,
					  struct mmrm_client_res_value *val)
{
	return -EOPNOTSUPP;
}

int __weak qcom_iommu_get_fault_ids(struct iommu_domain *domain,
				    struct qcom_iommu_fault_ids *f_ids)
{
	return -EOPNOTSUPP;
}
