// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_usb20(void);
int __init ch6n_init_musb_core(void);
void __exit ch6n_exit_mt6768_usb20(void);
void __exit ch6n_exit_musb_core(void);
int __init ch6n_init_mtk_usb20_0(void)
{
	int ret;
	ret = ch6n_init_mt6768_usb20();
	if (ret)
		pr_err("ch6n_init_mt6768_usb20 failed %d\n", ret);
	ret = ch6n_init_musb_core();
	if (ret)
		pr_err("ch6n_init_musb_core failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_usb20_0(void)
{
	ch6n_exit_musb_core();
	ch6n_exit_mt6768_usb20();
}
