// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_gz_trusty_gz_log(void);
int __init ch6n_init_gz_trusty_trusty_ipc(void);
int __init ch6n_init_gz_trusty_trusty(void);
int __init ch6n_init_gz_trusty_gz_log_2(void);
int __init ch6n_init_gz_main_2(void);
void __exit ch6n_exit_gz_trusty_gz_log(void);
void __exit ch6n_exit_gz_trusty_trusty_ipc(void);
void __exit ch6n_exit_gz_trusty_trusty(void);
int __init ch6n_init_mtk_geniezone_0(void)
{
	int ret;
	ret = ch6n_init_gz_trusty_gz_log();
	if (ret)
		pr_err("ch6n_init_gz_trusty_gz_log failed %d\n", ret);
	ret = ch6n_init_gz_trusty_trusty();
	if (ret)
		pr_err("ch6n_init_gz_trusty_trusty failed %d\n", ret);
	ret = ch6n_init_gz_trusty_trusty_ipc();
	if (ret)
		pr_err("ch6n_init_gz_trusty_trusty_ipc failed %d\n", ret);
	ret = ch6n_init_gz_trusty_gz_log_2();
	if (ret)
		pr_err("ch6n_init_gz_trusty_gz_log_2 failed %d\n", ret);
	ret = ch6n_init_gz_main_2();
	if (ret)
		pr_err("ch6n_init_gz_main_2 failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_geniezone_0(void)
{
	ch6n_exit_gz_trusty_trusty();
	ch6n_exit_gz_trusty_trusty_ipc();
	ch6n_exit_gz_trusty_gz_log();
}
