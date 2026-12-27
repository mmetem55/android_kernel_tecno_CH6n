// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_boost_manager(void);
int __init ch6n_init_extcon_usb(void);
void __exit ch6n_exit_boost_manager(void);
void __exit ch6n_exit_extcon_usb(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_extcon_usb();
	if (ret)
		pr_err("ch6n_init_extcon_usb failed %d\n", ret);
	ret = ch6n_init_boost_manager();
	if (ret)
		pr_err("ch6n_init_boost_manager failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_extcon_usb();
	ch6n_exit_boost_manager();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
