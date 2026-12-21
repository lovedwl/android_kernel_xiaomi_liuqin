// SPDX-License-Identifier: GPL-2.0-only
/*
 * Small vendor-API shims for the ported kgsl driver:
 *  - qcom_iommu_get_asid_nr(): the vendor arm-smmu exported the SMMU ASID of
 *    a domain; mainline keeps it in arm_smmu_domain::cfg.asid
 *    (= context bank index).
 */
#include "arm-smmu.h"

int qcom_iommu_get_asid_nr(struct iommu_domain *domain)
{
	struct arm_smmu_domain *smmu_domain =
		container_of(domain, struct arm_smmu_domain, domain);

	return smmu_domain->cfg.asid;
}
EXPORT_SYMBOL_GPL(qcom_iommu_get_asid_nr);

int qcom_iommu_get_context_bank_nr(struct iommu_domain *domain)
{
	struct arm_smmu_domain *smmu_domain =
		container_of(domain, struct arm_smmu_domain, domain);

	if (!smmu_domain->smmu)
		return -ENODEV;

	return smmu_domain->cfg.cbndx;
}
EXPORT_SYMBOL_GPL(qcom_iommu_get_context_bank_nr);
