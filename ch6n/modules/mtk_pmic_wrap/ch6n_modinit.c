// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_pwrap_hal(void);
int __init ch6n_init_mtk_pmic_wrap(void);
int __init ch6n_init_pwrap_regmap(void);
int __init ch6n_init_mtk_pmic_wrap_0(void)
{
	int ret;
	ret = ch6n_init_mt6768_pwrap_hal();
	if (ret)
		pr_err("ch6n_init_mt6768_pwrap_hal failed %d\n", ret);
	ret = ch6n_init_mtk_pmic_wrap();
	if (ret)
		pr_err("ch6n_init_mtk_pmic_wrap failed %d\n", ret);
	ret = ch6n_init_pwrap_regmap();
	if (ret)
		pr_err("ch6n_init_pwrap_regmap failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_pmic_wrap_0(void)
{
}
