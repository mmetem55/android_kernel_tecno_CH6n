#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_ccci_auxadc(void);
int __init ch6n_init_modem_sys1(void);
int __init ch6n_init_ccci_core(void);
int __init ch6n_init_mixdev_mix_event(void);
int __init ch6n_init_ccci_md_clk(void);
int __init ch6n_init_ccci_rtc(void);
int __init ch6n_init_hif_ccif(void);
int __init ch6n_init_hif_cldma(void);
int __init ch6n_init_hif_dpmaif(void);
int __init ch6n_init_mtk_eccci_1(void)
{
	int ret;
	ret = ch6n_init_ccci_core();
	if (ret)
		pr_err("ch6n_init_ccci_core failed %d\n", ret);
	ret = ch6n_init_mixdev_mix_event();
	if (ret)
		pr_err("ch6n_init_mixdev_mix_event failed %d\n", ret);
	ret = ch6n_init_ccci_auxadc();
	if (ret)
		pr_err("ch6n_init_ccci_auxadc failed %d\n", ret);
	ret = ch6n_init_ccci_md_clk();
	if (ret)
		pr_err("ch6n_init_ccci_md_clk failed %d\n", ret);
	ret = ch6n_init_ccci_rtc();
	if (ret)
		pr_err("ch6n_init_ccci_rtc failed %d\n", ret);
	ret = ch6n_init_hif_ccif();
	if (ret)
		pr_err("ch6n_init_hif_ccif failed %d\n", ret);
	ret = ch6n_init_hif_cldma();
	if (ret)
		pr_err("ch6n_init_hif_cldma failed %d\n", ret);
	ret = ch6n_init_hif_dpmaif();
	if (ret)
		pr_err("ch6n_init_hif_dpmaif failed %d\n", ret);
	ret = ch6n_init_modem_sys1();
	if (ret)
		pr_err("ch6n_init_modem_sys1 failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_eccci_1(void)
{
}
