// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_i2c_mtk(void);
int __init ch6n_init_i2c_mtk_debug(void);
void __exit ch6n_exit_i2c_mtk(void);
void __exit ch6n_exit_i2c_mtk_debug(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_i2c_mtk();
	if (ret)
		pr_err("ch6n_init_i2c_mtk failed %d\n", ret);
	ret = ch6n_init_i2c_mtk_debug();
	if (ret)
		pr_err("ch6n_init_i2c_mtk_debug failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_i2c_mtk_debug();
	ch6n_exit_i2c_mtk();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
