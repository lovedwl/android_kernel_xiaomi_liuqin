# SPDX-License-Identifier: GPL-2.0-only
ccflags-y += -I$(srctree)/drivers/net/ethernet/qualcomm/rmnet
obj-$(CONFIG_RMNET_WLAN) += rmnet_wlan.o
rmnet_wlan-y := rmnet_wlan_main.o \
		rmnet_wlan_genl.o \
		rmnet_wlan_stats.o \
		rmnet_wlan_fragment.o \
		rmnet_wlan_connection.o
