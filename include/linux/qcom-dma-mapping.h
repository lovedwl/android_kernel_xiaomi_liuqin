/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2021, The Linux Foundation. All rights reserved.
 */

/*
 * DMA_ATTR_SYS_CACHE_ONLY: used to indicate that the buffer should be mapped
 * with system cache only attributes.
 *
 * NOTE (ACK 7.3): Mainline Linux 7.3 occupies bits 10..14 in
 * <linux/dma-mapping.h> (DMA_ATTR_MMIO=10, DEBUGGING_IGNORE_CACHELINES=11,
 * REQUIRE_COHERENT=12, CC_SHARED=13, __DMA_ATTR_ALLOC_CC_SHARED=14).
 * Place all QCOM vendor DMA_ATTR_* bits at 20..27 so they never collide with
 * core DMA_ATTR_MMIO (skips cache sync!) or __DMA_ATTR_ALLOC_CC_SHARED
 * (makes iommu_dma_alloc() return NULL!).
 */
#define DMA_ATTR_SYS_CACHE_ONLY		(1UL << 20)

/*
 * DMA_ATTR_SYS_CACHE_ONLY_NWA: system cache only, no write allocate.
 */
#define DMA_ATTR_SYS_CACHE_ONLY_NWA	(1UL << 21)

/*
 * DMA_ATTR_SKIP_ZEROING: Do not zero mapping.
 */
#define DMA_ATTR_SKIP_ZEROING		(1UL << 22)
/*
 * DMA_ATTR_NO_DELAYED_UNMAP: Used by msm specific lazy mapping to indicate
 * that the mapping can be freed on unmap, rather than when the ion_buffer
 * is freed.
 */
#define DMA_ATTR_NO_DELAYED_UNMAP	(1UL << 23)
/*
 * DMA_ATTR_EXEC_MAPPING: The mapping has executable permissions.
 */
#define DMA_ATTR_EXEC_MAPPING		(1UL << 24)
/*
 * When passed to a DMA map call the DMA_ATTR_FORCE_COHERENT DMA
 * attribute can be used to force a buffer to be mapped as IO coherent.
 */
#define DMA_ATTR_FORCE_COHERENT		(1UL << 25)
/*
 * When passed to a DMA map call the DMA_ATTR_FORCE_NON_COHERENT DMA
 * attribute can be used to force a buffer to not be mapped as IO
 * coherent.
 */
#define DMA_ATTR_FORCE_NON_COHERENT	(1UL << 26)
/*
 * DMA_ATTR_DELAYED_UNMAP: Used by ION, it will ensure that mappings are not
 * removed on unmap but instead are removed when the ion_buffer is freed.
 */
#define DMA_ATTR_DELAYED_UNMAP		(1UL << 27)
/*
 * DMA_ATTR_IOMMU_USE_UPSTREAM_HINT: Normally an smmu will override any bus
 * attributes (i.e cacheablilty) provided by the client device. Some hardware
 * may be designed to use the original attributes instead.
 */
#define DMA_ATTR_IOMMU_USE_UPSTREAM_HINT	(DMA_ATTR_SYS_CACHE_ONLY)

/*
 * DMA_ATTR_IOMMU_USE_LLC_NWA: Overrides the bus attributes to use the System
 * Cache(LLC) with allocation policy as Inner Non-Cacheable, Outer Cacheable:
 * Write-Back, Read-Allocate, No Write-Allocate policy.
 */
#define DMA_ATTR_IOMMU_USE_LLC_NWA	(DMA_ATTR_SYS_CACHE_ONLY_NWA)

