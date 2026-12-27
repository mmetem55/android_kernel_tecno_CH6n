// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_pinctrl_mt6768(void);
int __init ch6n_init_pinctrl_mtk_common_v2_debug(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_pinctrl_mt6768();
	if (ret)
		pr_err("ch6n_init_pinctrl_mt6768 failed %d\n", ret);
	ret = ch6n_init_pinctrl_mtk_common_v2_debug();
	if (ret)
		pr_err("ch6n_init_pinctrl_mtk_common_v2_debug failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
