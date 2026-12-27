// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_freqhopping_drv(void);
int __init ch6n_init_mtk_freqhopping_0(void)
{
	int ret;
	ret = ch6n_init_mtk_freqhopping_drv();
	if (ret)
		pr_err("ch6n_init_mtk_freqhopping_drv failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_freqhopping_0(void)
{
}
