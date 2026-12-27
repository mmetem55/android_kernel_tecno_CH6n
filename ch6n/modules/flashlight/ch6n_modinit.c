// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_flashlight_core(void);
int __init ch6n_init_richtek_rt_flashlight(void);
int __init ch6n_init_richtek_rtfled(void);
void __exit ch6n_exit_flashlight_core(void);
void __exit ch6n_exit_richtek_rt_flashlight(void);
void __exit ch6n_exit_richtek_rtfled(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_richtek_rt_flashlight();
	if (ret)
		pr_err("ch6n_init_richtek_rt_flashlight failed %d\n", ret);
	ret = ch6n_init_richtek_rtfled();
	if (ret)
		pr_err("ch6n_init_richtek_rtfled failed %d\n", ret);
	ret = ch6n_init_flashlight_core();
	if (ret)
		pr_err("ch6n_init_flashlight_core failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_richtek_rtfled();
	ch6n_exit_richtek_rt_flashlight();
	ch6n_exit_flashlight_core();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
