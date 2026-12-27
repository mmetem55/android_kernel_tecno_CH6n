// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_power_gs(void);
int __init ch6n_init_mtk_power_gs_api(void);
void __exit ch6n_exit_mtk_power_gs(void);
int __init ch6n_init_mtk_power_gs_0(void)
{
	int ret;
	ret = ch6n_init_mtk_power_gs();
	if (ret)
		pr_err("ch6n_init_mtk_power_gs failed %d\n", ret);
	ret = ch6n_init_mtk_power_gs_api();
	if (ret)
		pr_err("ch6n_init_mtk_power_gs_api failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_power_gs_0(void)
{
	ch6n_exit_mtk_power_gs();
}
