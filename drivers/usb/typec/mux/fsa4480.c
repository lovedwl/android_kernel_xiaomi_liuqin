// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2021-2022 Linaro Ltd.
 * Copyright (C) 2018-2020 The Linux Foundation
 */

#include <linux/bits.h>
#include <linux/atomic.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>
#include <linux/usb/typec.h>
#include <linux/usb/typec_dp.h>
#include <linux/usb/typec_mux.h>
#include <linux/regulator/consumer.h>
#include <linux/usb/ucsi_glink.h>
#include <linux/soc/qcom/fsa4480-i2c.h>

#define FSA4480_DEVICE_ID	0x00
 #define FSA4480_DEVICE_ID_VENDOR_ID	GENMASK(7, 6)
 #define FSA4480_DEVICE_ID_VERSION_ID	GENMASK(5, 3)
 #define FSA4480_DEVICE_ID_REV_ID	GENMASK(2, 0)
#define FSA4480_SWITCH_ENABLE	0x04
#define FSA4480_SWITCH_SELECT	0x05
#define FSA4480_SWITCH_STATUS1	0x07
#define FSA4480_SLOW_L		0x08
#define FSA4480_SLOW_R		0x09
#define FSA4480_SLOW_MIC	0x0a
#define FSA4480_SLOW_SENSE	0x0b
#define FSA4480_SLOW_GND	0x0c
#define FSA4480_DELAY_L_R	0x0d
#define FSA4480_DELAY_L_MIC	0x0e
#define FSA4480_DELAY_L_SENSE	0x0f
#define FSA4480_DELAY_L_AGND	0x10
#define FSA4480_FUNCTION_ENABLE	0x12
#define FSA4480_RESET		0x1e
#define FSA4480_MAX_REGISTER	0x1f

#define FSA4480_ENABLE_DEVICE	BIT(7)
#define FSA4480_ENABLE_SBU	GENMASK(6, 5)
#define FSA4480_ENABLE_USB	GENMASK(4, 3)
#define FSA4480_ENABLE_SENSE	BIT(2)
#define FSA4480_ENABLE_MIC	BIT(1)
#define FSA4480_ENABLE_AGND	BIT(0)

#define FSA4480_SEL_SBU_REVERSE	GENMASK(6, 5)
#define FSA4480_SEL_USB		GENMASK(4, 3)
#define FSA4480_SEL_SENSE	BIT(2)
#define FSA4480_SEL_MIC		BIT(1)
#define FSA4480_SEL_AGND	BIT(0)

#define FSA4480_ENABLE_AUTO_JACK_DETECT	BIT(0)

struct fsa4480 {
	struct i2c_client *client;

	/* used to serialize concurrent change requests */
	struct mutex lock;

	struct typec_switch_dev *sw;
	struct typec_mux_dev *mux;

	struct regmap *regmap;

	enum typec_orientation orientation;
	unsigned long mode;
	unsigned int svid;

	u8 cur_enable;
	bool swap_sbu_lanes;

	/* Xiaomi vendor-compat state (fsa4480-i2c.ko blocking notifier chain). */
	struct blocking_notifier_head notifier;
	struct notifier_block ucsi_nb;
	atomic_t usbc_mode;
	struct work_struct usbc_analog_work;
};

static const struct regmap_config fsa4480_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = FSA4480_MAX_REGISTER,
	/* Accesses only done under fsa4480->lock */
	.disable_locking = true,
};

static int fsa4480_set(struct fsa4480 *fsa)
{
	bool reverse = (fsa->orientation == TYPEC_ORIENTATION_REVERSE);
	u8 enable = FSA4480_ENABLE_DEVICE;
	u8 sel = 0;

	if (fsa->swap_sbu_lanes)
		reverse = !reverse;

	/* USB Mode */
	if (fsa->mode < TYPEC_STATE_MODAL ||
	    (!fsa->svid && (fsa->mode == TYPEC_MODE_USB2 ||
			    fsa->mode == TYPEC_MODE_USB3))) {
		enable |= FSA4480_ENABLE_USB;
		sel = FSA4480_SEL_USB;
	} else if (fsa->svid) {
		switch (fsa->mode) {
		/* DP Only */
		case TYPEC_DP_STATE_C:
		case TYPEC_DP_STATE_E:
			enable |= FSA4480_ENABLE_SBU;
			if (reverse)
				sel = FSA4480_SEL_SBU_REVERSE;
			break;

		/* DP + USB */
		case TYPEC_DP_STATE_D:
		case TYPEC_DP_STATE_F:
			enable |= FSA4480_ENABLE_USB | FSA4480_ENABLE_SBU;
			sel = FSA4480_SEL_USB;
			if (reverse)
				sel |= FSA4480_SEL_SBU_REVERSE;
			break;

		default:
			return -EOPNOTSUPP;
		}
	} else if (fsa->mode == TYPEC_MODE_AUDIO) {
		/* Audio Accessory Mode, setup to auto Jack Detection */
		enable |= FSA4480_ENABLE_USB | FSA4480_ENABLE_AGND;
	} else
		return -EOPNOTSUPP;

	if (fsa->cur_enable & FSA4480_ENABLE_SBU) {
		/* Disable SBU output while re-configuring the switch */
		regmap_write(fsa->regmap, FSA4480_SWITCH_ENABLE,
			     fsa->cur_enable & ~FSA4480_ENABLE_SBU);

		/* 35us to allow the SBU switch to turn off */
		usleep_range(35, 1000);
	}

	regmap_write(fsa->regmap, FSA4480_SWITCH_SELECT, sel);
	regmap_write(fsa->regmap, FSA4480_SWITCH_ENABLE, enable);

	/* Start AUDIO JACK DETECTION to setup MIC, AGND & Sense muxes */
	if (enable & FSA4480_ENABLE_AGND)
		regmap_write(fsa->regmap, FSA4480_FUNCTION_ENABLE,
			     FSA4480_ENABLE_AUTO_JACK_DETECT);

	if (enable & FSA4480_ENABLE_SBU) {
		/* 15us to allow the SBU switch to turn on again */
		usleep_range(15, 1000);
	}

	fsa->cur_enable = enable;

	return 0;
}

/*
 * Xiaomi vendor-compat API expected by the 5.10 audio machine driver
 * (wcd-mbhc-v2.c wcd_mbhc_start/wcd_mbhc_usbc_ana_event_handler, waipio.c
 * msm_usbc_swap_gnd_mic) and by techpack/display dp_aux.c.  The mainline
 * fsa4480 mux driver only exposes typec switch/mux, so export the three
 * stock entry points (fsa4480-i2c.ko 0x14e8/0x11a4/0x1360) here and feed
 * the blocking notifier from the ucsi_glink connector-status notification.
 */
static void fsa4480_usbc_update_settings(struct fsa4480 *fsa, u32 switch_control,
					 u32 switch_enable)
{
	u32 prev_control, prev_enable;

	regmap_read(fsa->regmap, FSA4480_SWITCH_SELECT, &prev_control);
	regmap_read(fsa->regmap, FSA4480_SWITCH_ENABLE, &prev_enable);
	if (prev_control == switch_control && prev_enable == switch_enable)
		return;

	regmap_write(fsa->regmap, FSA4480_SWITCH_ENABLE, 0x80);
	regmap_write(fsa->regmap, FSA4480_SWITCH_SELECT, switch_control);
	/* FSA4480 chip hardware requirement */
	usleep_range(50, 55);
	regmap_write(fsa->regmap, FSA4480_SWITCH_ENABLE, switch_enable);
	fsa->cur_enable = switch_enable;
}

static int fsa4480_validate_display_port_settings(struct fsa4480 *fsa)
{
	u32 switch_status = 0;

	regmap_read(fsa->regmap, FSA4480_SWITCH_STATUS1, &switch_status);
	if (switch_status != 0x23 && switch_status != 0x1C) {
		pr_err("AUX SBU1/2 switch status is invalid = %u\n", switch_status);
		return -EIO;
	}
	return 0;
}

int fsa4480_switch_event(struct device_node *node, enum fsa_function event)
{
	struct i2c_client *client;
	struct fsa4480 *fsa;
	unsigned int switch_control = 0;
	int ret = 0;

	client = of_find_i2c_device_by_node(node);
	if (!client)
		return -EINVAL;
	fsa = i2c_get_clientdata(client);
	if (!fsa || !fsa->regmap) {
		put_device(&client->dev);
		return -EINVAL;
	}

	mutex_lock(&fsa->lock);
	switch (event) {
	case FSA_MIC_GND_SWAP:
		ret = regmap_read(fsa->regmap, FSA4480_SWITCH_SELECT,
				  &switch_control);
		if (ret)
			break;
		if ((switch_control & 0x07) == 0x07)
			switch_control = 0x0;
		else
			switch_control = 0x7;
		fsa4480_usbc_update_settings(fsa, switch_control, 0x9F);
		ret = 1;
		break;
	case FSA_USBC_ORIENTATION_CC1:
		fsa4480_usbc_update_settings(fsa, 0x18, 0xF8);
		ret = fsa4480_validate_display_port_settings(fsa);
		break;
	case FSA_USBC_ORIENTATION_CC2:
		fsa4480_usbc_update_settings(fsa, 0x78, 0xF8);
		ret = fsa4480_validate_display_port_settings(fsa);
		break;
	case FSA_USBC_DISPLAYPORT_DISCONNECTED:
		fsa4480_usbc_update_settings(fsa, 0x18, 0x98);
		break;
	default:
		break;
	}
	mutex_unlock(&fsa->lock);
	put_device(&client->dev);

	return ret;
}
EXPORT_SYMBOL(fsa4480_switch_event);

static void fsa4480_usbc_analog_setup_switches(struct fsa4480 *fsa)
{
	int mode = atomic_read(&fsa->usbc_mode);

	if (mode == TYPEC_ACCESSORY_AUDIO || mode == TYPEC_ACCESSORY_NONE) {
		mutex_lock(&fsa->lock);
		if (mode == TYPEC_ACCESSORY_AUDIO) {
			fsa4480_usbc_update_settings(fsa, 0x00, 0x9F);
			fsa->mode = TYPEC_MODE_AUDIO;
			fsa->svid = 0;
		} else {
			fsa4480_usbc_update_settings(fsa, 0x18, 0x98);
			fsa->mode = TYPEC_STATE_SAFE;
			fsa->svid = 0;
		}
		mutex_unlock(&fsa->lock);
		blocking_notifier_call_chain(&fsa->notifier, mode, NULL);
	}
}

static void fsa4480_usbc_analog_work_fn(struct work_struct *work)
{
	struct fsa4480 *fsa = container_of(work, struct fsa4480, usbc_analog_work);

	if (!fsa)
		return;
	fsa4480_usbc_analog_setup_switches(fsa);
}

static int fsa4480_usbc_event_changed(struct notifier_block *nb,
				      unsigned long evt, void *ptr)
{
	struct fsa4480 *fsa = container_of(nb, struct fsa4480, ucsi_nb);
	enum typec_accessory acc;

	if (!fsa || !ptr)
		return -EINVAL;
	acc = ((struct ucsi_glink_constat_info *)ptr)->acc;

	if (acc != TYPEC_ACCESSORY_AUDIO && acc != TYPEC_ACCESSORY_NONE)
		return 0;
	if (atomic_read(&fsa->usbc_mode) == acc)
		return 0;

	atomic_set(&fsa->usbc_mode, acc);
	queue_work(system_wq, &fsa->usbc_analog_work);
	return 0;
}

int fsa4480_reg_notifier(struct notifier_block *nb, struct device_node *node)
{
	struct i2c_client *client;
	struct fsa4480 *fsa;
	int rc;

	client = of_find_i2c_device_by_node(node);
	if (!client)
		return -EINVAL;
	fsa = i2c_get_clientdata(client);
	if (!fsa) {
		put_device(&client->dev);
		return -EINVAL;
	}

	rc = blocking_notifier_chain_register(&fsa->notifier, nb);
	if (rc) {
		put_device(&client->dev);
		return rc;
	}
	if (atomic_read(&fsa->usbc_mode) == TYPEC_ACCESSORY_AUDIO)
		fsa4480_usbc_analog_setup_switches(fsa);

	put_device(&client->dev);
	return rc;
}
EXPORT_SYMBOL(fsa4480_reg_notifier);

int fsa4480_unreg_notifier(struct notifier_block *nb, struct device_node *node)
{
	struct i2c_client *client;
	struct fsa4480 *fsa;
	bool list_empty;
	int rc;

	client = of_find_i2c_device_by_node(node);
	if (!client)
		return -EINVAL;
	fsa = i2c_get_clientdata(client);
	if (!fsa) {
		put_device(&client->dev);
		return -EINVAL;
	}

	rc = blocking_notifier_chain_unregister(&fsa->notifier, nb);
	down_read(&fsa->notifier.rwsem);
	list_empty = !rcu_access_pointer(fsa->notifier.head);
	up_read(&fsa->notifier.rwsem);

	if (list_empty &&
	    atomic_read(&fsa->usbc_mode) == TYPEC_ACCESSORY_AUDIO) {
		mutex_lock(&fsa->lock);
		fsa4480_usbc_update_settings(fsa, 0x18, 0x98);
		fsa->mode = TYPEC_STATE_SAFE;
		fsa->svid = 0;
		mutex_unlock(&fsa->lock);
	}

	put_device(&client->dev);
	return rc;
}
EXPORT_SYMBOL(fsa4480_unreg_notifier);

static int fsa4480_switch_set(struct typec_switch_dev *sw,
			      enum typec_orientation orientation)
{
	struct fsa4480 *fsa = typec_switch_get_drvdata(sw);
	int ret = 0;

	mutex_lock(&fsa->lock);

	if (fsa->orientation != orientation) {
		fsa->orientation = orientation;

		ret = fsa4480_set(fsa);
	}

	mutex_unlock(&fsa->lock);

	return ret;
}

static int fsa4480_mux_set(struct typec_mux_dev *mux, struct typec_mux_state *state)
{
	struct fsa4480 *fsa = typec_mux_get_drvdata(mux);
	int ret = 0;

	mutex_lock(&fsa->lock);

	if (fsa->mode != state->mode) {
		fsa->mode = state->mode;

		if (state->alt)
			fsa->svid = state->alt->svid;
		else
			fsa->svid = 0; // No SVID

		ret = fsa4480_set(fsa);
	}

	mutex_unlock(&fsa->lock);

	return ret;
}

enum {
	NORMAL_LANE_MAPPING,
	INVERT_LANE_MAPPING,
};

#define DATA_LANES_COUNT	2

static const int supported_data_lane_mapping[][DATA_LANES_COUNT] = {
	[NORMAL_LANE_MAPPING] = { 0, 1 },
	[INVERT_LANE_MAPPING] = { 1, 0 },
};

static int fsa4480_parse_data_lanes_mapping(struct fsa4480 *fsa)
{
	struct fwnode_handle *ep;
	u32 data_lanes[DATA_LANES_COUNT];
	int ret, i, j;

	ep = fwnode_graph_get_next_endpoint(dev_fwnode(&fsa->client->dev), NULL);
	if (!ep)
		return 0;

	ret = fwnode_property_read_u32_array(ep, "data-lanes", data_lanes, DATA_LANES_COUNT);
	if (ret == -EINVAL)
		/* Property isn't here, consider default mapping */
		goto out_done;
	if (ret) {
		dev_err(&fsa->client->dev, "invalid data-lanes property: %d\n", ret);
		goto out_error;
	}

	for (i = 0; i < ARRAY_SIZE(supported_data_lane_mapping); i++) {
		for (j = 0; j < DATA_LANES_COUNT; j++) {
			if (data_lanes[j] != supported_data_lane_mapping[i][j])
				break;
		}

		if (j == DATA_LANES_COUNT)
			break;
	}

	switch (i) {
	case NORMAL_LANE_MAPPING:
		break;
	case INVERT_LANE_MAPPING:
		fsa->swap_sbu_lanes = true;
		break;
	default:
		dev_err(&fsa->client->dev, "invalid data-lanes mapping\n");
		ret = -EINVAL;
		goto out_error;
	}

out_done:
	ret = 0;

out_error:
	fwnode_handle_put(ep);

	return ret;
}

static int fsa4480_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct typec_switch_desc sw_desc = { };
	struct typec_mux_desc mux_desc = { };
	struct fsa4480 *fsa;
	int val = 0;
	int ret;

	fsa = devm_kzalloc(dev, sizeof(*fsa), GFP_KERNEL);
	if (!fsa)
		return -ENOMEM;

	fsa->client = client;
	mutex_init(&fsa->lock);

	ret = fsa4480_parse_data_lanes_mapping(fsa);
	if (ret)
		return ret;

	fsa->regmap = devm_regmap_init_i2c(client, &fsa4480_regmap_config);
	if (IS_ERR(fsa->regmap))
		return dev_err_probe(dev, PTR_ERR(fsa->regmap), "failed to initialize regmap\n");

	ret = devm_regulator_get_enable_optional(dev, "vcc");
	if (ret && ret != -ENODEV)
		return dev_err_probe(dev, ret, "Failed to get regulator\n");

	ret = regmap_read(fsa->regmap, FSA4480_DEVICE_ID, &val);
	if (ret)
		return dev_err_probe(dev, -ENODEV, "FSA4480 not found\n");

	dev_dbg(dev, "Found FSA4480 v%lu.%lu (Vendor ID = %lu)\n",
		FIELD_GET(FSA4480_DEVICE_ID_VERSION_ID, val),
		FIELD_GET(FSA4480_DEVICE_ID_REV_ID, val),
		FIELD_GET(FSA4480_DEVICE_ID_VENDOR_ID, val));

	/* Safe mode */
	fsa->cur_enable = FSA4480_ENABLE_DEVICE | FSA4480_ENABLE_USB;
	fsa->mode = TYPEC_STATE_SAFE;
	fsa->orientation = TYPEC_ORIENTATION_NONE;

	/* set default settings */
	regmap_write(fsa->regmap, FSA4480_SLOW_L, 0x00);
	regmap_write(fsa->regmap, FSA4480_SLOW_R, 0x00);
	regmap_write(fsa->regmap, FSA4480_SLOW_MIC, 0x00);
	regmap_write(fsa->regmap, FSA4480_SLOW_SENSE, 0x00);
	regmap_write(fsa->regmap, FSA4480_SLOW_GND, 0x00);
	regmap_write(fsa->regmap, FSA4480_DELAY_L_R, 0x00);
	regmap_write(fsa->regmap, FSA4480_DELAY_L_MIC, 0x00);
	regmap_write(fsa->regmap, FSA4480_DELAY_L_SENSE, 0x00);
	regmap_write(fsa->regmap, FSA4480_DELAY_L_AGND, 0x09);
	regmap_write(fsa->regmap, FSA4480_SWITCH_SELECT, FSA4480_SEL_USB);
	regmap_write(fsa->regmap, FSA4480_SWITCH_ENABLE, fsa->cur_enable);

	sw_desc.drvdata = fsa;
	sw_desc.fwnode = dev_fwnode(dev);
	sw_desc.set = fsa4480_switch_set;

	fsa->sw = typec_switch_register(dev, &sw_desc);
	if (IS_ERR(fsa->sw))
		return dev_err_probe(dev, PTR_ERR(fsa->sw), "failed to register typec switch\n");

	mux_desc.drvdata = fsa;
	mux_desc.fwnode = dev_fwnode(dev);
	mux_desc.set = fsa4480_mux_set;

	fsa->mux = typec_mux_register(dev, &mux_desc);
	if (IS_ERR(fsa->mux)) {
		typec_switch_unregister(fsa->sw);
		return dev_err_probe(dev, PTR_ERR(fsa->mux), "failed to register typec mux\n");
	}

	BLOCKING_INIT_NOTIFIER_HEAD(&fsa->notifier);
	INIT_WORK(&fsa->usbc_analog_work, fsa4480_usbc_analog_work_fn);
	atomic_set(&fsa->usbc_mode, TYPEC_ACCESSORY_NONE);
	fsa->ucsi_nb.notifier_call = fsa4480_usbc_event_changed;
	fsa->ucsi_nb.priority = 0;
	register_ucsi_glink_notifier(&fsa->ucsi_nb);

	i2c_set_clientdata(client, fsa);
	return 0;
}

static void fsa4480_remove(struct i2c_client *client)
{
	struct fsa4480 *fsa = i2c_get_clientdata(client);

	unregister_ucsi_glink_notifier(&fsa->ucsi_nb);
	cancel_work_sync(&fsa->usbc_analog_work);
	typec_mux_unregister(fsa->mux);
	typec_switch_unregister(fsa->sw);
}

static const struct i2c_device_id fsa4480_table[] = {
	{ .name = "fsa4480" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, fsa4480_table);

static const struct of_device_id fsa4480_of_table[] = {
	{ .compatible = "fcs,fsa4480" },
	{ }
};
MODULE_DEVICE_TABLE(of, fsa4480_of_table);

static struct i2c_driver fsa4480_driver = {
	.driver = {
		.name = "fsa4480",
		.of_match_table = fsa4480_of_table,
	},
	.probe		= fsa4480_probe,
	.remove		= fsa4480_remove,
	.id_table	= fsa4480_table,
};
module_i2c_driver(fsa4480_driver);

MODULE_DESCRIPTION("ON Semiconductor FSA4480 driver");
MODULE_LICENSE("GPL v2");
