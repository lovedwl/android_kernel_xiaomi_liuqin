# SPDX-License-Identifier: GPL-2.0-only
#
# Makefile for the RMNET driver (datarmnet core)
#

ifeq ($(CONFIG_ARCH_WAIPIO),y)
ccflags-y += -DRMNET_LA_PLATFORM
endif

obj-$(CONFIG_RMNET_CORE) += rmnet_core.o

rmnet_core-y := \
	rmnet_config.o \
	rmnet_handlers.o \
	rmnet_descriptor.o \
	rmnet_genl.o \
	rmnet_map_command.o \
	rmnet_map_data.o \
	rmnet_module.o \
	rmnet_vnd.o \
	rmnet_ll.o \
	rmnet_ll_ipa.o \
	qmi_rmnet.o \
	wda_qmi.o \
	dfc_qmi.o \
	dfc_qmap.o \
	rmnet_qmap.o \
	rmnet_ll_qmap.o

obj-$(CONFIG_RMNET_CTL) += rmnet_ctl.o

rmnet_ctl-y := \
	rmnet_ctl_client.o \
	rmnet_ctl_ipa.o

obj-$(CONFIG_RMNET_APS) += aps/
obj-$(CONFIG_RMNET_OFFLOAD) += offload/
obj-$(CONFIG_RMNET_PERF) += perf/
obj-$(CONFIG_RMNET_PERF_TETHER) += perf_tether/
obj-$(CONFIG_RMNET_SCH) += sch/
obj-$(CONFIG_RMNET_SHS) += shs/
obj-$(CONFIG_RMNET_WLAN) += wlan/
