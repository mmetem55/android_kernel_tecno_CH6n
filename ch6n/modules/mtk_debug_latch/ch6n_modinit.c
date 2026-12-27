// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_cache_parity_cache_parity(void);
int __init ch6n_init_lastbus_lastbus(void);
int __init ch6n_init_lastbus_mt6768_plat_lastbus(void);
int __init ch6n_init_plat_dbg_info_plat_dbg_info(void);
int __init ch6n_init_plat_dbg_info_plat_sram_flag(void);
int __init ch6n_init_mtk_debug_latch_0(void)
{
	int ret;
	ret = ch6n_init_plat_dbg_info_plat_dbg_info();
	if (ret)
		pr_err("ch6n_init_plat_dbg_info_plat_dbg_info failed %d\n", ret);
	ret = ch6n_init_plat_dbg_info_plat_sram_flag();
	if (ret)
		pr_err("ch6n_init_plat_dbg_info_plat_sram_flag failed %d\n", ret);
	ret = ch6n_init_cache_parity_cache_parity();
	if (ret)
		pr_err("ch6n_init_cache_parity_cache_parity failed %d\n", ret);
	ret = ch6n_init_lastbus_mt6768_plat_lastbus();
	if (ret)
		pr_err("ch6n_init_lastbus_mt6768_plat_lastbus failed %d\n", ret);
	ret = ch6n_init_lastbus_lastbus();
	if (ret)
		pr_err("ch6n_init_lastbus_lastbus failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_debug_latch_0(void)
{
}
