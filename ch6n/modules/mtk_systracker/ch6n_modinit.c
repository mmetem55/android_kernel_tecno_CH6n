// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_systracker_platform(void);
int __init ch6n_init_systracker_interface_v2(void);
void __exit ch6n_exit_systracker_interface_v2(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mt6768_systracker_platform();
	if (ret)
		pr_err("ch6n_init_mt6768_systracker_platform failed %d\n", ret);
	ret = ch6n_init_systracker_interface_v2();
	if (ret)
		pr_err("ch6n_init_systracker_interface_v2 failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_systracker_interface_v2();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
