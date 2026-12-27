// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_dev_mgr(void);
int __init ch6n_init_proc(void);
void __exit ch6n_exit_dev_mgr(void);
void __exit ch6n_exit_proc(void);
int __init ch6n_init_mtk_trusted_mem_0(void)
{
	int ret;
	ret = ch6n_init_dev_mgr();
	if (ret)
		pr_err("ch6n_init_dev_mgr failed %d\n", ret);
	ret = ch6n_init_proc();
	if (ret)
		pr_err("ch6n_init_proc failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_trusted_mem_0(void)
{
	ch6n_exit_proc();
	ch6n_exit_dev_mgr();
}
