#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_mtk_dramc(void);
void __exit ch6n_exit_mt6768_mtk_dramc(void);
int __init ch6n_init_mtk_dramc_0(void)
{
	int ret;
	ret = ch6n_init_mt6768_mtk_dramc();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_dramc failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_dramc_0(void)
{
	ch6n_exit_mt6768_mtk_dramc();
}
