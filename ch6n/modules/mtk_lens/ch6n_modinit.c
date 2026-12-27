// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_main_main_lens(void);
int __init ch6n_init_main2_main2_lens(void);
int __init ch6n_init_main3_main3_lens(void);
int __init ch6n_init_sub_sub_lens(void);
int __init ch6n_init_sub2_sub2_lens(void);
void __exit ch6n_exit_main_main_lens(void);
void __exit ch6n_exit_main2_main2_lens(void);
void __exit ch6n_exit_main3_main3_lens(void);
void __exit ch6n_exit_sub_sub_lens(void);
void __exit ch6n_exit_sub2_sub2_lens(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_main_main_lens();
	if (ret)
		pr_err("ch6n_init_main_main_lens failed %d\n", ret);
	ret = ch6n_init_main2_main2_lens();
	if (ret)
		pr_err("ch6n_init_main2_main2_lens failed %d\n", ret);
	ret = ch6n_init_main3_main3_lens();
	if (ret)
		pr_err("ch6n_init_main3_main3_lens failed %d\n", ret);
	ret = ch6n_init_sub_sub_lens();
	if (ret)
		pr_err("ch6n_init_sub_sub_lens failed %d\n", ret);
	ret = ch6n_init_sub2_sub2_lens();
	if (ret)
		pr_err("ch6n_init_sub2_sub2_lens failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_sub2_sub2_lens();
	ch6n_exit_sub_sub_lens();
	ch6n_exit_main3_main3_lens();
	ch6n_exit_main2_main2_lens();
	ch6n_exit_main_main_lens();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
