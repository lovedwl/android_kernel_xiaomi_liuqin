// SPDX-License-Identifier: GPL-2.0
/*
 * xHCI secondary event ring / transfer ring APIs used by the USB audio QMI
 * offload service.
 *
 * Copyright (c) 2019,2021 The Linux Foundation. All rights reserved.
 *
 * Ported to 6.12: the secondary interrupter is now created through the
 * upstream xhci_create_secondary_interrupter() API and the stop endpoint
 * command through the exported xhci_stop_endpoint_sync().
 */

#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/dma-mapping.h>
#include <linux/usb.h>
#include <linux/usb/hcd.h>

#include "xhci.h"

struct xhci_sec_ring {
	struct xhci_hcd			*xhci;
	struct xhci_interrupter		*ir;
	struct xhci_ring		*ring;
	unsigned int			intr_num;
	struct list_head		list;
};

static LIST_HEAD(xhci_sec);
static DEFINE_MUTEX(xhci_sec_lock);

struct xhci_ring *xhci_sec_event_ring_setup(struct usb_device *udev, unsigned int intr_num)
{
	struct usb_hcd *hcd = bus_to_hcd(udev->bus);
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	struct xhci_interrupter *ir;
	struct xhci_sec_ring *sec;

	if (udev->state == USB_STATE_NOTATTACHED || !HCD_RH_RUNNING(hcd))
		return ERR_PTR(-ENODEV);

	if ((xhci->xhc_state & XHCI_STATE_HALTED) ||
	    intr_num >= xhci->max_interrupters) {
		xhci_err(xhci, "%s:state %x intr# %d\n", __func__,
			 xhci->xhc_state, intr_num);
		return ERR_PTR(-EINVAL);
	}

	mutex_lock(&xhci_sec_lock);
	list_for_each_entry(sec, &xhci_sec, list) {
		if (sec->xhci == xhci && sec->intr_num == intr_num) {
			mutex_unlock(&xhci_sec_lock);
			return sec->ring;
		}
	}
	mutex_unlock(&xhci_sec_lock);

	ir = xhci_create_secondary_interrupter(hcd, 0 /* default segs */, 0,
					       intr_num);
	if (!ir) {
		xhci_err(xhci, "sec event ring setup failed inter#%d\n",
			 intr_num);
		return ERR_PTR(-EINVAL);
	}

	sec = kzalloc(sizeof(*sec), GFP_KERNEL);
	if (!sec) {
		xhci_remove_secondary_interrupter(hcd, ir);
		return ERR_PTR(-ENOMEM);
	}

	sec->xhci = xhci;
	sec->ir = ir;
	sec->ring = ir->event_ring;
	sec->intr_num = intr_num;

	mutex_lock(&xhci_sec_lock);
	list_add_tail(&sec->list, &xhci_sec);
	mutex_unlock(&xhci_sec_lock);

	return sec->ring;
}

int xhci_sec_event_ring_cleanup(struct usb_device *udev, struct xhci_ring *ring)
{
	struct usb_hcd *hcd = bus_to_hcd(udev->bus);
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	struct xhci_sec_ring *sec;
	int ret = 0;

	mutex_lock(&xhci_sec_lock);
	list_for_each_entry(sec, &xhci_sec, list) {
		if (sec->ring == ring) {
			list_del(&sec->list);
			mutex_unlock(&xhci_sec_lock);
			xhci_remove_secondary_interrupter(hcd, sec->ir);
			kfree(sec);
			return 0;
		}
	}
	mutex_unlock(&xhci_sec_lock);

	xhci_warn(xhci, "%s: event ring %pK not found\n", __func__, ring);
	return ret;
}

phys_addr_t xhci_get_sec_event_ring_phys_addr(struct usb_device *udev,
		struct xhci_ring *ring, dma_addr_t *dma)
{
	struct usb_hcd *hcd = bus_to_hcd(udev->bus);
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	struct device *dev = hcd->self.sysdev;
	struct sg_table sgt;
	phys_addr_t pa;
	struct xhci_sec_ring *sec;

	if (udev->state == USB_STATE_NOTATTACHED || !HCD_RH_RUNNING(hcd) ||
	    (xhci->xhc_state & XHCI_STATE_HALTED))
		return 0;

	mutex_lock(&xhci_sec_lock);
	list_for_each_entry(sec, &xhci_sec, list) {
		if (sec->ring == ring) {
			if (dma_get_sgtable(dev, &sgt, ring->first_seg->trbs,
					    ring->first_seg->dma,
					    TRB_SEGMENT_SIZE)) {
				mutex_unlock(&xhci_sec_lock);
				return 0;
			}

			*dma = ring->first_seg->dma;
			pa = page_to_phys(sg_page(sgt.sgl));
			sg_free_table(&sgt);
			mutex_unlock(&xhci_sec_lock);

			return pa;
		}
	}
	mutex_unlock(&xhci_sec_lock);

	return 0;
}

phys_addr_t xhci_get_xfer_ring_phys_addr(struct usb_device *udev,
			struct usb_host_endpoint *ep, dma_addr_t *dma)
{
	unsigned int ep_index;
	struct xhci_virt_device *virt_dev;
	struct usb_hcd *hcd = bus_to_hcd(udev->bus);
	struct device *dev = hcd->self.sysdev;
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	struct sg_table sgt;
	phys_addr_t pa;

	if (udev->state == USB_STATE_NOTATTACHED || !HCD_RH_RUNNING(hcd))
		return 0;

	if (!ep || !udev->parent || !udev->slot_id ||
	    !xhci->devs[udev->slot_id]) {
		xhci_dbg(xhci, "%s: called with invalid args\n", __func__);
		return 0;
	}

	virt_dev = xhci->devs[udev->slot_id];
	if (virt_dev->udev != udev) {
		xhci_dbg(xhci, "%s: udev and virt_dev does not match\n",
			 __func__);
		return 0;
	}

	if (xhci->xhc_state & XHCI_STATE_HALTED)
		return 0;

	ep_index = xhci_get_endpoint_index(&ep->desc);

	if (virt_dev->eps[ep_index].ring &&
	    virt_dev->eps[ep_index].ring->first_seg) {
		if (dma_get_sgtable(dev, &sgt,
				    virt_dev->eps[ep_index].ring->first_seg->trbs,
				    virt_dev->eps[ep_index].ring->first_seg->dma,
				    TRB_SEGMENT_SIZE))
			return 0;

		*dma = virt_dev->eps[ep_index].ring->first_seg->dma;
		pa = page_to_phys(sg_page(sgt.sgl));
		sg_free_table(&sgt);

		return pa;
	}

	return 0;
}

int xhci_stop_endpoint(struct usb_device *udev, struct usb_host_endpoint *ep)
{
	struct usb_hcd *hcd = bus_to_hcd(udev->bus);
	struct xhci_hcd *xhci = hcd_to_xhci(hcd);
	unsigned int ep_index;
	struct xhci_virt_device *virt_dev;

	if (!ep || !udev->parent || !udev->slot_id ||
	    !xhci->devs[udev->slot_id]) {
		xhci_dbg(xhci, "%s: called with invalid args\n", __func__);
		return -EINVAL;
	}

	virt_dev = xhci->devs[udev->slot_id];
	if (virt_dev->udev != udev)
		return -EINVAL;

	if (xhci->xhc_state & XHCI_STATE_HALTED)
		return -ENODEV;

	ep_index = xhci_get_endpoint_index(&ep->desc);

	return xhci_stop_endpoint_sync(xhci, &virt_dev->eps[ep_index], 0,
				       GFP_NOIO);
}
