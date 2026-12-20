# SPDX-License-Identifier: GPL-2.0

obj-$(CONFIG_GUNYAH_HYPERCALLS)		+= gunyah.o

gunyah_rsc_mgr-y += rsc_mgr.o rsc_mgr_rpc.o vm_mgr.o vm_mgr_mem.o
gunyah_rsc_mgr-$(CONFIG_DMA_CMA) += vm_mgr_cma_mem.o
obj-$(CONFIG_GUNYAH) += gunyah_rsc_mgr.o gunyah_vcpu.o
obj-$(CONFIG_GUNYAH_QCOM_TRUSTED_VM) += gunyah_qtvm.o
obj-$(CONFIG_GUNYAH_PLATFORM_HOOKS) += gunyah_platform_hooks.o
obj-$(CONFIG_GUNYAH_QCOM_PLATFORM) += gunyah_qcom.o
obj-$(CONFIG_GUNYAH_IRQFD) += gunyah_irqfd.o
obj-$(CONFIG_GUNYAH_IOEVENTFD) += gunyah_ioeventfd.o

obj-$(CONFIG_GH_CTRL)		+= gh_ctrl.o
obj-$(CONFIG_GH_MSGQ)		+= gh_msgq.o
obj-$(CONFIG_GH_RM_DRV)		+= gh_rm_drv.o
gh_rm_drv-y			:= gh_rm_core.o gh_rm_iface.o
obj-$(CONFIG_GH_DBL)		+= gh_dbl.o
obj-$(CONFIG_GH_IRQ_LEND)	+= gh_irq_lend.o
obj-$(CONFIG_GH_MEM_NOTIFIER)	+= gh_mem_notifier.o
obj-$(CONFIG_GH_VIRT_WATCHDOG)	+= gh_virt_wdt.o
obj-$(CONFIG_GH_VIRTIO_BACKEND)	+= gh_virtio_backend.o
obj-$(CONFIG_GH_GUEST_POPS)	+= gh_guest_pops.o
obj-$(CONFIG_GH_VM_LOADER)	+= gh_vm_loader.o
gh_vm_loader-y			:= gh_vm_loader_core.o gh_vm_loader_sec.o
