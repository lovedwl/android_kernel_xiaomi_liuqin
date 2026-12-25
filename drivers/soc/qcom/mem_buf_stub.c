// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal local-only stand-in for the Qualcomm mem_buf (memory lending to
 * other VMs) helpers used by qseecom / smcinvoke / the qcom dma-buf heaps,
 * for the 6.12 port.
 *
 * The real implementation (drivers/soc/qcom/mem_buf/, ~4k lines) depends on
 * the vendor Gunyah stack (gh_msgq / gh_rm_drv) which is not in mainline
 * 6.12.  Everything here implements the "single VM, HLOS owns the buffer"
 * case: there is no hypervisor and no other VM to lend memory to, so a
 * vmperm is just an ownership/permission record on the local VM with
 * RWX rights, and lending/sharing/retrieving to another VM is unsupported.
 */
#include <linux/dma-buf.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/mem-buf.h>
#include <linux/mem-buf-exporter.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <soc/qcom/secure_buffer.h>

#include "../../dma-buf/heaps/deferred-free-helper.h"

struct mem_buf_vmperm {
	u32 flags;
	u32 mapcount;
	int current_vm_perms;
	struct mutex lock;
	struct sg_table *sgt;
	struct dma_buf *dmabuf;
	mem_buf_dma_buf_destructor dtor;
	void *dtor_data;
};

static struct mem_buf_vmperm *mem_buf_vmperm_stub_alloc(struct sg_table *sgt,
							u32 flags)
{
	struct mem_buf_vmperm *vmperm;

	vmperm = kzalloc(sizeof(*vmperm), GFP_KERNEL);
	if (!vmperm)
		return ERR_PTR(-ENOMEM);

	mutex_init(&vmperm->lock);
	vmperm->sgt = sgt;
	vmperm->flags = flags;
	vmperm->current_vm_perms = PERM_READ | PERM_WRITE | PERM_EXEC;
	return vmperm;
}

struct mem_buf_vmperm *mem_buf_vmperm_alloc(struct sg_table *sgt)
{
	return mem_buf_vmperm_stub_alloc(sgt, 0);
}
EXPORT_SYMBOL(mem_buf_vmperm_alloc);

struct mem_buf_vmperm *mem_buf_vmperm_alloc_staticvm(struct sg_table *sgt,
						      int *vmids, int *perms,
						      u32 nr_acl_entries)
{
	return mem_buf_vmperm_stub_alloc(sgt, MEM_BUF_WRAPPER_FLAG_STATIC_VM);
}
EXPORT_SYMBOL(mem_buf_vmperm_alloc_staticvm);

struct mem_buf_vmperm *mem_buf_vmperm_alloc_accept(struct sg_table *sgt,
						   gh_memparcel_handle_t hdl)
{
	return mem_buf_vmperm_stub_alloc(sgt, MEM_BUF_WRAPPER_FLAG_ACCEPT);
}
EXPORT_SYMBOL(mem_buf_vmperm_alloc_accept);

int mem_buf_vmperm_release(struct mem_buf_vmperm *vmperm)
{
	int ret = 0;

	if (!vmperm)
		return 0;

	if (vmperm->dtor)
		ret = vmperm->dtor(vmperm->dtor_data);

	mutex_destroy(&vmperm->lock);
	kfree(vmperm);
	return ret;
}
EXPORT_SYMBOL(mem_buf_vmperm_release);

void mem_buf_vmperm_pin(struct mem_buf_vmperm *vmperm)
{
	if (!vmperm)
		return;
	mutex_lock(&vmperm->lock);
	vmperm->mapcount++;
	mutex_unlock(&vmperm->lock);
}
EXPORT_SYMBOL(mem_buf_vmperm_pin);

void mem_buf_vmperm_unpin(struct mem_buf_vmperm *vmperm)
{
	if (!vmperm)
		return;
	mutex_lock(&vmperm->lock);
	if (vmperm->mapcount)
		vmperm->mapcount--;
	mutex_unlock(&vmperm->lock);
}
EXPORT_SYMBOL(mem_buf_vmperm_unpin);

bool mem_buf_vmperm_can_cmo(struct mem_buf_vmperm *vmperm)
{
	u32 perms = PERM_READ | PERM_WRITE;
	bool ret;

	if (!vmperm)
		return false;
	mutex_lock(&vmperm->lock);
	ret = ((vmperm->current_vm_perms & perms) == perms) && vmperm->mapcount;
	mutex_unlock(&vmperm->lock);
	return ret;
}
EXPORT_SYMBOL(mem_buf_vmperm_can_cmo);

bool mem_buf_vmperm_can_mmap(struct mem_buf_vmperm *vmperm,
			     struct vm_area_struct *vma)
{
	bool ret = false;

	if (!vmperm)
		return false;
	mutex_lock(&vmperm->lock);
	if (!vmperm->mapcount)
		goto unlock;
	if (!(vmperm->current_vm_perms & PERM_READ))
		goto unlock;
	if (!(vmperm->current_vm_perms & PERM_WRITE) && (vma->vm_flags & VM_WRITE))
		goto unlock;
	if (!(vmperm->current_vm_perms & PERM_EXEC) && (vma->vm_flags & VM_EXEC))
		goto unlock;
	ret = true;
unlock:
	mutex_unlock(&vmperm->lock);
	return ret;
}
EXPORT_SYMBOL(mem_buf_vmperm_can_mmap);

bool mem_buf_vmperm_can_vmap(struct mem_buf_vmperm *vmperm)
{
	u32 perms = PERM_READ | PERM_WRITE;
	bool ret;

	if (!vmperm)
		return false;
	mutex_lock(&vmperm->lock);
	ret = ((vmperm->current_vm_perms & perms) == perms) && vmperm->mapcount;
	mutex_unlock(&vmperm->lock);
	return ret;
}
EXPORT_SYMBOL(mem_buf_vmperm_can_vmap);

int mem_buf_dma_buf_attach(struct dma_buf *dmabuf,
			   struct dma_buf_attachment *attachment)
{
	struct mem_buf_dma_buf_ops *ops;

	ops = container_of(dmabuf->ops, struct mem_buf_dma_buf_ops, dma_ops);
	return ops->attach(dmabuf, attachment);
}
EXPORT_SYMBOL(mem_buf_dma_buf_attach);

struct mem_buf_vmperm *to_mem_buf_vmperm(struct dma_buf *dmabuf)
{
	struct mem_buf_dma_buf_ops *ops;

	if (dmabuf->ops->attach != mem_buf_dma_buf_attach)
		return ERR_PTR(-EINVAL);

	ops = container_of(dmabuf->ops, struct mem_buf_dma_buf_ops, dma_ops);
	return ops->lookup(dmabuf);
}
EXPORT_SYMBOL(to_mem_buf_vmperm);

struct dma_buf *mem_buf_dma_buf_export(struct dma_buf_export_info *exp_info,
				       struct mem_buf_dma_buf_ops *ops)
{
	struct dma_buf_ops *dma_ops = &ops->dma_ops;
	struct dma_buf *dmabuf;
	struct mem_buf_vmperm *vmperm;

	if (dma_ops->attach != mem_buf_dma_buf_attach) {
		if (!dma_ops->attach)
			dma_ops->attach = mem_buf_dma_buf_attach;
		else
			return ERR_PTR(-EINVAL);
	}
	exp_info->ops = dma_ops;

	dmabuf = dma_buf_export(exp_info);
	if (IS_ERR(dmabuf))
		return dmabuf;

	vmperm = to_mem_buf_vmperm(dmabuf);
	if (IS_ERR(vmperm)) {
		dma_buf_put(dmabuf);
		return ERR_PTR(-EINVAL);
	}

	vmperm->dmabuf = dmabuf;
	return dmabuf;
}
EXPORT_SYMBOL(mem_buf_dma_buf_export);

int mem_buf_dma_buf_set_destructor(struct dma_buf *dmabuf,
				   mem_buf_dma_buf_destructor dtor,
				   void *dtor_data)
{
	struct mem_buf_vmperm *vmperm = to_mem_buf_vmperm(dmabuf);

	if (IS_ERR(vmperm))
		return PTR_ERR(vmperm);

	mutex_lock(&vmperm->lock);
	vmperm->dtor = dtor;
	vmperm->dtor_data = dtor_data;
	mutex_unlock(&vmperm->lock);
	return 0;
}
EXPORT_SYMBOL(mem_buf_dma_buf_set_destructor);

bool mem_buf_dma_buf_exclusive_owner(struct dma_buf *dmabuf)
{
	struct mem_buf_vmperm *vmperm;
	bool ret;

	if (!dmabuf || !dmabuf->ops ||
	    dmabuf->ops->attach != mem_buf_dma_buf_attach)
		return false;

	vmperm = to_mem_buf_vmperm(dmabuf);
	if (IS_ERR(vmperm))
		return false;

	mutex_lock(&vmperm->lock);
	ret = !vmperm->flags;
	mutex_unlock(&vmperm->lock);
	return ret;
}
EXPORT_SYMBOL(mem_buf_dma_buf_exclusive_owner);

int mem_buf_dma_buf_copy_vmperm(struct dma_buf *dmabuf, int **vmids,
				int **perms, int *nr_acl_entries)
{
	/* Lending to other VMs is not supported by this stub. */
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(mem_buf_dma_buf_copy_vmperm);

/*
 * 6.12 port: implements the msm_vidc_memory_alloc() secure bitstream BIN
 * use case (vmids={VMID_CP_BITSTREAM}, perms={PERM_READ|PERM_WRITE}).
 * There is no Gunyah here, so do the ownership transfer with
 * qcom_scm_assign_mem() (hyp assign) over the vmperm's *original*
 * scatterlist entries (sgt->orig_nents -- never the dma-merged
 * sgt->nents).  On a partial failure, assign the already-done segments
 * back to HLOS.
 */
static int mem_buf_lend_hyp_assign(struct sg_table *sgt,
				   struct mem_buf_lend_kernel_arg *arg)
{
	struct qcom_scm_vmperm *newvm;
	struct scatterlist *sg;
	u64 src_bits, dst_bits = 0, cur;
	int i, j, ret = 0, assigned = 0;

	if (!sgt || !sgt->sgl || !sgt->orig_nents || !arg ||
	    !arg->nr_acl_entries || !arg->vmids || !arg->perms)
		return -EINVAL;

	newvm = kcalloc(arg->nr_acl_entries, sizeof(*newvm), GFP_KERNEL);
	if (!newvm)
		return -ENOMEM;

	for (i = 0; i < arg->nr_acl_entries; i++) {
		if (arg->vmids[i] < 0 || arg->vmids[i] >= 64) {
			ret = -EINVAL;
			goto out_free;
		}
		newvm[i].vmid = arg->vmids[i];
		newvm[i].perm = arg->perms[i];
		dst_bits |= BIT_ULL(arg->vmids[i]);
	}
	src_bits = BIT_ULL(VMID_HLOS);

	for_each_sg(sgt->sgl, sg, sgt->orig_nents, i) {
		if (!sg->length)
			continue;
		cur = src_bits;
		ret = qcom_scm_assign_mem(sg_phys(sg), sg->length, &cur,
					  newvm, arg->nr_acl_entries);
		if (ret) {
			pr_err("%s: assign failed for seg %d (%pa+%u): %d\n",
			       __func__, i, &(phys_addr_t){sg_phys(sg)},
			       sg->length, ret);
			break;
		}
		assigned = i + 1;
	}

	if (ret && assigned > 0) {
		struct qcom_scm_vmperm oldvm = {
			.vmid = VMID_HLOS,
			.perm = PERM_READ | PERM_WRITE | PERM_EXEC,
		};
		int rb_ret;

		for_each_sg(sgt->sgl, sg, assigned, j) {
			if (!sg->length)
				continue;
			cur = dst_bits;
			rb_ret = qcom_scm_assign_mem(sg_phys(sg), sg->length,
						     &cur, &oldvm, 1);
			if (rb_ret)
				pr_err("%s: rollback failed for seg %d: %d\n",
				       __func__, j, rb_ret);
		}
	}

out_free:
	kfree(newvm);
	return ret;
}

int mem_buf_lend(struct dma_buf *dmabuf, struct mem_buf_lend_kernel_arg *arg)
{
	struct mem_buf_vmperm *vmperm;
	int i, ret;

	if (!dmabuf || !dmabuf->ops || !arg || !arg->nr_acl_entries ||
	    !arg->vmids || !arg->perms)
		return -EINVAL;

	/*
	 * Only the msm_vidc secure-bitstream BIN use case is implemented
	 * here.  Leave every other caller (e.g. eva msm_smem, which relies
	 * on -EOPNOTSUPP to take its own cvp_scm_assign_sgt fallback)
	 * unchanged.
	 */
	if (arg->nr_acl_entries != 1 || arg->vmids[0] != VMID_CP_BITSTREAM)
		return -EOPNOTSUPP;

	vmperm = to_mem_buf_vmperm(dmabuf);
	if (IS_ERR(vmperm))
		return PTR_ERR(vmperm);

	/* LEND must not target the current owner (HLOS). */
	for (i = 0; i < arg->nr_acl_entries; i++) {
		if (arg->vmids[i] == VMID_HLOS)
			return -EINVAL;
	}

	mutex_lock(&vmperm->lock);
	if (vmperm->flags & (MEM_BUF_WRAPPER_FLAG_LENDSHARE |
			     MEM_BUF_WRAPPER_FLAG_STATIC_VM |
			     MEM_BUF_WRAPPER_FLAG_ACCEPT)) {
		ret = -EINVAL;
		goto unlock;
	}

	ret = mem_buf_lend_hyp_assign(vmperm->sgt, arg);
	if (!ret) {
		vmperm->flags |= MEM_BUF_WRAPPER_FLAG_LENDSHARE;
		vmperm->current_vm_perms = 0; /* HLOS no longer owns it */
	}
unlock:
	mutex_unlock(&vmperm->lock);
	return ret;
}
EXPORT_SYMBOL(mem_buf_lend);

int mem_buf_share(struct dma_buf *dmabuf, struct mem_buf_lend_kernel_arg *arg)
{
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(mem_buf_share);

struct dma_buf *mem_buf_retrieve(struct mem_buf_retrieve_kernel_arg *arg)
{
	return ERR_PTR(-EOPNOTSUPP);
}
EXPORT_SYMBOL(mem_buf_retrieve);

int mem_buf_reclaim(struct dma_buf *dmabuf)
{
	return -EOPNOTSUPP;
}
EXPORT_SYMBOL(mem_buf_reclaim);

/*
 * The qcom system heap (built into qcom_dma_heaps) frees through the
 * deferred-free helper.  Upstream ships that helper as a separate module
 * (CONFIG_DMABUF_HEAPS_DEFERRED_FREE), but this file already provides the
 * symbol for the built-in side, so that module is disabled to avoid two
 * exporters of deferred_free(); free synchronously instead.
 */
void deferred_free(struct deferred_freelist_item *item,
		   void (*free_fn)(struct deferred_freelist_item *i,
				   enum df_reason reason),
		   size_t nr_pages)
{
	item->nr_pages = nr_pages;
	item->free = free_fn;
	free_fn(item, DF_NORMAL);
}
EXPORT_SYMBOL_GPL(deferred_free);
