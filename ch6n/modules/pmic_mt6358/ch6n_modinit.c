// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_pmic_dummy_chr_type_det(void);
int __init ch6n_init_pmic_throttling_dlpt(void);
int __init ch6n_init_upmu(void);
int __init ch6n_init_mt6358_gauge(void);
int __init ch6n_init_pmic_ipi(void);
void __exit ch6n_exit_upmu(void);
void __exit ch6n_exit_mt6358_gauge(void);
int __init ch6n_init_pmic_mt6358_0(void)
{
	int ret;
	/* built-in initcall order: fs, fs, device, late, late */
	ret = ch6n_init_upmu();
	if (ret)
		pr_err("ch6n_init_upmu failed %d\n", ret);
	ret = ch6n_init_pmic_throttling_dlpt();
	if (ret)
		pr_err("ch6n_init_pmic_throttling_dlpt failed %d\n", ret);
	ret = ch6n_init_mt6358_gauge();
	if (ret)
		pr_err("ch6n_init_mt6358_gauge failed %d\n", ret);
	ret = ch6n_init_pmic_dummy_chr_type_det();
	if (ret)
		pr_err("ch6n_init_pmic_dummy_chr_type_det failed %d\n", ret);
	ret = ch6n_init_pmic_ipi();
	if (ret)
		pr_err("ch6n_init_pmic_ipi failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_pmic_mt6358_0(void)
{
	ch6n_exit_mt6358_gauge();
	ch6n_exit_upmu();
}
