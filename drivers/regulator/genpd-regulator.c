// SPDX-License-Identifier: GPL-2.0-only
/*
 * Generic genpd-backed regulator bridge.
 *
 * Bridges mainline Linux power-domains (e.g. gpucc/dispcc GDSCs) to vendor
 * drivers (msm_kgsl, techpack/display) that expect a regulator supply
 * (vddcx-supply, vdd-supply) and REGULATOR_EVENT_DISABLE notifications.
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/of_regulator.h>

struct genpd_regulator_data {
	struct device *dev;
	struct regulator_desc desc;
	bool enabled;
};

static int genpd_regulator_enable(struct regulator_dev *rdev)
{
	struct genpd_regulator_data *data = rdev_get_drvdata(rdev);
	int ret;

	if (data->enabled)
		return 0;

	ret = pm_runtime_resume_and_get(data->dev);
	if (ret < 0)
		return ret;

	data->enabled = true;
	return 0;
}

static int genpd_regulator_disable(struct regulator_dev *rdev)
{
	struct genpd_regulator_data *data = rdev_get_drvdata(rdev);

	if (!data->enabled)
		return 0;

	data->enabled = false;
	return pm_runtime_put_sync(data->dev);
}

static int genpd_regulator_is_enabled(struct regulator_dev *rdev)
{
	struct genpd_regulator_data *data = rdev_get_drvdata(rdev);

	return data->enabled ? 1 : 0;
}

static int genpd_regulator_set_mode(struct regulator_dev *rdev,
				    unsigned int mode)
{
	struct genpd_regulator_data *data = rdev_get_drvdata(rdev);
	bool hwmode;

	if (mode == REGULATOR_MODE_FAST)
		hwmode = true;
	else if (mode == REGULATOR_MODE_NORMAL)
		hwmode = false;
	else
		return -EINVAL;

	return dev_pm_genpd_set_hwmode(data->dev, hwmode);
}

static unsigned int genpd_regulator_get_mode(struct regulator_dev *rdev)
{
	struct genpd_regulator_data *data = rdev_get_drvdata(rdev);

	return dev_pm_genpd_get_hwmode(data->dev) ?
		REGULATOR_MODE_FAST : REGULATOR_MODE_NORMAL;
}

static const struct regulator_ops genpd_regulator_ops = {
	.enable		= genpd_regulator_enable,
	.disable	= genpd_regulator_disable,
	.is_enabled	= genpd_regulator_is_enabled,
	.set_mode	= genpd_regulator_set_mode,
	.get_mode	= genpd_regulator_get_mode,
};

static int genpd_regulator_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct genpd_regulator_data *data;
	struct regulator_config config = {};
	struct regulator_init_data *init_data;
	struct regulator_dev *rdev;
	const char *name;
	int ret;

	data = devm_kzalloc(dev, sizeof(*data), GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	data->dev = dev;

	ret = of_property_read_string(dev->of_node, "regulator-name", &name);
	if (ret)
		name = dev_name(dev);

	data->desc.name = name;
	data->desc.type = REGULATOR_VOLTAGE;
	data->desc.owner = THIS_MODULE;
	data->desc.ops = &genpd_regulator_ops;
	if (of_property_present(dev->of_node, "vin-supply"))
		data->desc.supply_name = "vin";

	init_data = of_get_regulator_init_data(dev, dev->of_node, &data->desc);
	if (!init_data)
		return -ENOMEM;

	init_data->constraints.valid_ops_mask |=
		REGULATOR_CHANGE_STATUS | REGULATOR_CHANGE_MODE;
	init_data->constraints.valid_modes_mask |=
		REGULATOR_MODE_NORMAL | REGULATOR_MODE_FAST;

	ret = devm_pm_runtime_enable(dev);
	if (ret)
		return ret;

	config.dev = dev;
	config.init_data = init_data;
	config.driver_data = data;
	config.of_node = dev->of_node;

	rdev = devm_regulator_register(dev, &data->desc, &config);
	if (IS_ERR(rdev))
		return dev_err_probe(dev, PTR_ERR(rdev),
				     "failed to register genpd regulator %s\n", name);

	return 0;
}

static const struct of_device_id genpd_regulator_of_match[] = {
	{ .compatible = "qcom,genpd-regulator" },
	{ }
};
MODULE_DEVICE_TABLE(of, genpd_regulator_of_match);

static struct platform_driver genpd_regulator_driver = {
	.probe = genpd_regulator_probe,
	.driver = {
		.name = "genpd-regulator",
		.of_match_table = genpd_regulator_of_match,
	},
};

static int __init genpd_regulator_init(void)
{
	return platform_driver_register(&genpd_regulator_driver);
}
subsys_initcall(genpd_regulator_init);

static void __exit genpd_regulator_exit(void)
{
	platform_driver_unregister(&genpd_regulator_driver);
}
module_exit(genpd_regulator_exit);

MODULE_DESCRIPTION("Generic genpd-backed regulator bridge");
MODULE_LICENSE("GPL");
