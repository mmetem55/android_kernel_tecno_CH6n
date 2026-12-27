// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_thermal_monitor(void);
int __init ch6n_init_mtk_cooler_shutdown(void);
int __init ch6n_init_mtk_cooler_backlight_cus(void);
int __init ch6n_init_mtk_cooler_kshutdown(void);
int __init ch6n_init_mtk_cooler_cam(void);
int __init ch6n_init_common_mtk_thermal_platform(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_battery(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_bts(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_btsmdpa(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_cpu_noBank(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_pa(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_pa_thput(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_charger(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_wmt(void);
int __init ch6n_init_common_thermal_zones_mtk_tsAll(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_imgsensor(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_dctm(void);
int __init ch6n_init_common_thermal_zones_mtk_ts_pmic(void);
int __init ch6n_init_common_coolers_mtk_ta(void);
int __init ch6n_init_common_coolers_mtk_cooler_mutt(void);
int __init ch6n_init_common_coolers_mtk_cooler_bcct_v1(void);
int __init ch6n_init_common_coolers_mtk_cooler_atm(void);
int __init ch6n_init_common_coolers_mtk_cooler_dtm(void);
int __init ch6n_init_common_coolers_mtk_cooler_sysrst(void);
int __init ch6n_init_common_coolers_mtk_cooler_VR_FPS(void);
int __init ch6n_init_mt6768_src_mtk_ts_6358buck1(void);
int __init ch6n_init_mt6768_src_mtk_ts_6358buck2(void);
int __init ch6n_init_mt6768_src_mtk_ts_6358buck3(void);
void __exit ch6n_exit_common_thermal_zones_mtk_ts_charger(void);
void __exit ch6n_exit_common_coolers_mtk_cooler_VR_FPS(void);
void __exit ch6n_exit_common_coolers_mtk_cooler_bcct_v1(void);

/* order of the stock kernel initcalls */
int __init ch6n_init_mtk_thermal_0(void)
{
	int ret;
	ret = ch6n_init_mtk_thermal_monitor();
	if (ret)
		pr_err("ch6n_init_mtk_thermal_monitor failed %d\n", ret);
	ret = ch6n_init_mtk_cooler_shutdown();
	if (ret)
		pr_err("ch6n_init_mtk_cooler_shutdown failed %d\n", ret);
	ret = ch6n_init_mtk_cooler_backlight_cus();
	if (ret)
		pr_err("ch6n_init_mtk_cooler_backlight_cus failed %d\n", ret);
	ret = ch6n_init_mtk_cooler_kshutdown();
	if (ret)
		pr_err("ch6n_init_mtk_cooler_kshutdown failed %d\n", ret);
	ret = ch6n_init_mtk_cooler_cam();
	if (ret)
		pr_err("ch6n_init_mtk_cooler_cam failed %d\n", ret);
	ret = ch6n_init_common_mtk_thermal_platform();
	if (ret)
		pr_err("ch6n_init_common_mtk_thermal_platform failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_battery();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_battery failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_bts();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_bts failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_btsmdpa();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_btsmdpa failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_cpu_noBank();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_cpu_noBank failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_pa();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_pa failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_pa_thput();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_pa_thput failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_charger();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_charger failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_wmt();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_wmt failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_tsAll();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_tsAll failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_imgsensor();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_imgsensor failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_dctm();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_dctm failed %d\n", ret);
	ret = ch6n_init_common_thermal_zones_mtk_ts_pmic();
	if (ret)
		pr_err("ch6n_init_common_thermal_zones_mtk_ts_pmic failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_ta();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_ta failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_mutt();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_mutt failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_bcct_v1();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_bcct_v1 failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_atm();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_atm failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_dtm();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_dtm failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_sysrst();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_sysrst failed %d\n", ret);
	ret = ch6n_init_common_coolers_mtk_cooler_VR_FPS();
	if (ret)
		pr_err("ch6n_init_common_coolers_mtk_cooler_VR_FPS failed %d\n", ret);
	ret = ch6n_init_mt6768_src_mtk_ts_6358buck1();
	if (ret)
		pr_err("ch6n_init_mt6768_src_mtk_ts_6358buck1 failed %d\n", ret);
	ret = ch6n_init_mt6768_src_mtk_ts_6358buck2();
	if (ret)
		pr_err("ch6n_init_mt6768_src_mtk_ts_6358buck2 failed %d\n", ret);
	ret = ch6n_init_mt6768_src_mtk_ts_6358buck3();
	if (ret)
		pr_err("ch6n_init_mt6768_src_mtk_ts_6358buck3 failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_thermal_0(void)
{
	ch6n_exit_common_coolers_mtk_cooler_bcct_v1();
	ch6n_exit_common_coolers_mtk_cooler_VR_FPS();
	ch6n_exit_common_thermal_zones_mtk_ts_charger();
}
