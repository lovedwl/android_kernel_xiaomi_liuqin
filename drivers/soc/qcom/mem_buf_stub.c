// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal stand-in for the Qualcomm mem_buf (memory lending to other VMs)
 * helpers used by qseecom / smcinvoke, for the 6.12 port.
 *
 * The real implementation (drivers/soc/qcom/mem_buf/, ~4.2k lines) depends on
 * the vendor Gunyah stack (gh_msgq / gh_rm_drv, ~9.3k lines) which is not in
 * mainline 6.12.  All three helpers only ever apply to dma-bufs exported by
 * mem_buf; for every other dma-buf (ion / dma-heap) the original code maps to
 * the values below, so behaviour is unchanged for non-VM buffers.
 * If VM memory lending is ever needed, port the real subsystem.
 */
#include <linux/dma-buf.h>
#include <linux/mem-buf.h>
#include <linux/module.h>

bool mem_buf_dma_buf_exclusive_owner(struct dma_buf *dmabuf)
{
	/* not a mem_buf-owned buffer */
	return false;
}
EXPORT_SYMBOL(mem_buf_dma_buf_exclusive_owner);

int mem_buf_dma_buf_copy_vmperm(struct dma_buf *dmabuf, int **vmids,
				int **perms, int *nr_acl_entries)
{
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(mem_buf_dma_buf_copy_vmperm);

int mem_buf_dma_buf_set_destructor(struct dma_buf *dmabuf,
				   mem_buf_dma_buf_destructor dtor,
				   void *dtor_data)
{
	return 0;
}
EXPORT_SYMBOL(mem_buf_dma_buf_set_destructor);
