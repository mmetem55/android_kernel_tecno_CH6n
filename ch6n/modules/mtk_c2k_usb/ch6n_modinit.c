// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_rawbulk(void);
int __init ch6n_via_usb_funcs_init(void);
void __exit ch6n_via_usb_funcs_exit(void);
int __init ch6n_init_rawbulk_transfer(void);
void __exit ch6n_exit_rawbulk_transfer(void);
int __init ch6n_init_mtk_c2k_usb_0(void)
{
	int ret;
	ret = ch6n_init_rawbulk();
	if (ret)
		pr_err("ch6n_init_rawbulk failed %d\n", ret);
	ret = ch6n_init_rawbulk_transfer();
	if (ret)
		pr_err("ch6n_init_rawbulk_transfer failed %d\n", ret);
	ret = ch6n_via_usb_funcs_init();
	if (ret)
		pr_err("via usb funcs failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_c2k_usb_0(void)
{
	ch6n_via_usb_funcs_exit();
	ch6n_exit_rawbulk_transfer();
}
