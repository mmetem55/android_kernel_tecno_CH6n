// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_src_mtk_ppm_cpi(void);
int __init ch6n_init_src_mtk_ppm_policy_dlpt(void);
int __init ch6n_init_src_mtk_ppm_policy_force_limit(void);
int __init ch6n_init_src_mtk_ppm_policy_hard_user_limit(void);
int __init ch6n_init_src_mtk_ppm_policy_ptpod(void);
int __init ch6n_init_src_mtk_ppm_policy_pwr_thro(void);
int __init ch6n_init_src_mtk_ppm_policy_sys_boost(void);
int __init ch6n_init_src_mtk_ppm_policy_thermal(void);
int __init ch6n_init_src_mtk_ppm_policy_user_limit(void);
int __init ch6n_init_src_mtk_ppm_policy_ut(void);
int __init ch6n_init_src_mtk_ppm_main(void);
int __init ch6n_init_src_mtk_ppm_policy_lcm_off(void);
int __init ch6n_init_src_mach_mt6768_mtk_ppm_power_data(void);
void __exit ch6n_exit_src_mtk_ppm_cpi(void);
void __exit ch6n_exit_src_mtk_ppm_policy_dlpt(void);
void __exit ch6n_exit_src_mtk_ppm_policy_force_limit(void);
void __exit ch6n_exit_src_mtk_ppm_policy_hard_user_limit(void);
void __exit ch6n_exit_src_mtk_ppm_policy_ptpod(void);
void __exit ch6n_exit_src_mtk_ppm_policy_pwr_thro(void);
void __exit ch6n_exit_src_mtk_ppm_policy_sys_boost(void);
void __exit ch6n_exit_src_mtk_ppm_policy_thermal(void);
void __exit ch6n_exit_src_mtk_ppm_policy_user_limit(void);
void __exit ch6n_exit_src_mtk_ppm_policy_ut(void);
void __exit ch6n_exit_src_mtk_ppm_main(void);
void __exit ch6n_exit_src_mtk_ppm_policy_lcm_off(void);
int __init ch6n_init_mtk_ppm_0(void)
{
	int ret;
	ret = ch6n_init_src_mtk_ppm_main();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_main failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_cpi();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_cpi failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_dlpt();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_dlpt failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_force_limit();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_force_limit failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_hard_user_limit();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_hard_user_limit failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_ptpod();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_ptpod failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_pwr_thro();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_pwr_thro failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_sys_boost();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_sys_boost failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_thermal();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_thermal failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_user_limit();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_user_limit failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_ut();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_ut failed %d\n", ret);
	ret = ch6n_init_src_mtk_ppm_policy_lcm_off();
	if (ret)
		pr_err("ch6n_init_src_mtk_ppm_policy_lcm_off failed %d\n", ret);
	ret = ch6n_init_src_mach_mt6768_mtk_ppm_power_data();
	if (ret)
		pr_err("ch6n_init_src_mach_mt6768_mtk_ppm_power_data failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_ppm_0(void)
{
	ch6n_exit_src_mtk_ppm_policy_lcm_off();
	ch6n_exit_src_mtk_ppm_main();
	ch6n_exit_src_mtk_ppm_policy_ut();
	ch6n_exit_src_mtk_ppm_policy_user_limit();
	ch6n_exit_src_mtk_ppm_policy_thermal();
	ch6n_exit_src_mtk_ppm_policy_sys_boost();
	ch6n_exit_src_mtk_ppm_policy_pwr_thro();
	ch6n_exit_src_mtk_ppm_policy_ptpod();
	ch6n_exit_src_mtk_ppm_policy_hard_user_limit();
	ch6n_exit_src_mtk_ppm_policy_force_limit();
	ch6n_exit_src_mtk_ppm_policy_dlpt();
	ch6n_exit_src_mtk_ppm_cpi();
}
