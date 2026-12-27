// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6358_core(void);
int __init ch6n_init_mt6358_misc(void);
int __init ch6n_init_mt635x_ot_debug(void);
void __exit ch6n_exit_mt6358_misc(void);
void __exit ch6n_exit_mt635x_ot_debug(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mt6358_core();
	if (ret)
		pr_err("ch6n_init_mt6358_core failed %d\n", ret);
	ret = ch6n_init_mt6358_misc();
	if (ret)
		pr_err("ch6n_init_mt6358_misc failed %d\n", ret);
	ret = ch6n_init_mt635x_ot_debug();
	if (ret)
		pr_err("ch6n_init_mt635x_ot_debug failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_mt635x_ot_debug();
	ch6n_exit_mt6358_misc();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
