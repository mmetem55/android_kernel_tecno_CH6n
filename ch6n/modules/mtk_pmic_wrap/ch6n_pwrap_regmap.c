// SPDX-License-Identifier: GPL-2.0
/*
 * The PMIC (mt6358-pmic) is a DT child of the pmic wrapper. In the vendor kernel
 * drivers/soc/mediatek/mtk-pmic-wrap.c binds the wrapper node, provides the
 * regmap the PMIC MFD takes from its parent and creates the child devices.
 * That driver has no MT6768 support in 6.18, while the wrapper HAL already
 * drives the hardware, so do those two things on top of the HAL.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/types.h>

s32 pwrap_read(u32 adr, u32 *rdata);
s32 pwrap_write(u32 adr, u32 wdata);

static int ch6n_pwrap_reg_read(void *context, unsigned int reg, unsigned int *val)
{
	u32 data = 0;

	if (pwrap_read(reg, &data))
		return -EIO;
	*val = data;
	return 0;
}

static int ch6n_pwrap_reg_write(void *context, unsigned int reg, unsigned int val)
{
	return pwrap_write(reg, val) ? -EIO : 0;
}

static const struct regmap_config ch6n_pwrap_regmap_config = {
	.reg_bits = 16,
	.val_bits = 16,
	.reg_stride = 2,
	.reg_read = ch6n_pwrap_reg_read,
	.reg_write = ch6n_pwrap_reg_write,
	.max_register = 0xffff,
	.fast_io = true,
};

static int ch6n_pwrap_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct regmap *regmap;

	regmap = devm_regmap_init(dev, NULL, NULL, &ch6n_pwrap_regmap_config);
	if (IS_ERR(regmap))
		return PTR_ERR(regmap);

	return devm_of_platform_populate(dev);
}

static const struct of_device_id ch6n_pwrap_of_match[] = {
	{ .compatible = "mediatek,mt6768-pwrap" },
	{ }
};

static struct platform_driver ch6n_pwrap_driver = {
	.probe = ch6n_pwrap_probe,
	.driver = {
		.name = "ch6n-pwrap-regmap",
		.of_match_table = ch6n_pwrap_of_match,
	},
};

int __init ch6n_init_pwrap_regmap(void)
{
	return platform_driver_register(&ch6n_pwrap_driver);
}
