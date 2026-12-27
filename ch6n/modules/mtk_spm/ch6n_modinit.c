// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_common_mtk_sleep_init(void);
int __init ch6n_init_mt6768_mtk_idle_cond_check(void);
int __init ch6n_init_mt6768_mtk_idle_module_plat(void);
int __init ch6n_init_mt6768_mtk_spm_resource_req_console(void);
int __init ch6n_init_mt6768_mtk_spm_suspend(void);
int __init ch6n_init_mtk_spm_0(void)
{
	int ret;
	ret = ch6n_init_common_mtk_sleep_init();
	if (ret)
		pr_err("ch6n_init_common_mtk_sleep_init failed %d\n", ret);
	ret = ch6n_init_mt6768_mtk_idle_cond_check();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_idle_cond_check failed %d\n", ret);
	ret = ch6n_init_mt6768_mtk_idle_module_plat();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_idle_module_plat failed %d\n", ret);
	ret = ch6n_init_mt6768_mtk_spm_resource_req_console();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_spm_resource_req_console failed %d\n", ret);
	ret = ch6n_init_mt6768_mtk_spm_suspend();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_spm_suspend failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_spm_0(void)
{
}
