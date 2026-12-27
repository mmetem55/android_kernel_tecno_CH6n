// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mrdump_full(void);
int __init ch6n_init_mrdump_key_setup(void);
int __init ch6n_init_mrdump_mini(void);
int __init ch6n_init_mrdump_panic(void);
void __exit ch6n_exit_mrdump_key_setup(void);
int __init ch6n_init_mtk_mrdump_0(void)
{
	int ret;
	ret = ch6n_init_mrdump_panic();
	if (ret)
		pr_err("ch6n_init_mrdump_panic failed %d\n", ret);
	ret = ch6n_init_mrdump_full();
	if (ret)
		pr_err("ch6n_init_mrdump_full failed %d\n", ret);
	ret = ch6n_init_mrdump_key_setup();
	if (ret)
		pr_err("ch6n_init_mrdump_key_setup failed %d\n", ret);
	ret = ch6n_init_mrdump_mini();
	if (ret)
		pr_err("ch6n_init_mrdump_mini failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_mrdump_0(void)
{
	ch6n_exit_mrdump_key_setup();
}
