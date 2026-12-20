# SPDX-License-Identifier: GPL-2.0-only
ccflags-y += -I$(srctree)/drivers/net/ethernet/qualcomm/rmnet
obj-$(CONFIG_RMNET_OFFLOAD) += rmnet_offload.o
rmnet_offload-y := rmnet_offload_state.o rmnet_offload_main.o \
		   rmnet_offload_engine.o rmnet_offload_tcp.o \
		   rmnet_offload_udp.o rmnet_offload_stats.o \
		   rmnet_offload_knob.o
