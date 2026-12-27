// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_src_1_2_ccu_drv(void);
void __exit ch6n_exit_src_1_2_ccu_drv(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_src_1_2_ccu_drv();
	if (ret)
		pr_err("ch6n_init_src_1_2_ccu_drv failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_src_1_2_ccu_drv();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
