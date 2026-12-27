// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_mtk_chip(void);
int __init ch6n_init_mtk_chip_common(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mt6768_mtk_chip();
	if (ret)
		pr_err("ch6n_init_mt6768_mtk_chip failed %d\n", ret);
	ret = ch6n_init_mtk_chip_common();
	if (ret)
		pr_err("ch6n_init_mtk_chip_common failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
