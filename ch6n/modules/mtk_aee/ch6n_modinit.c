// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_aed_aed_main(void);
int __init ch6n_init_aed_monitor_hang(void);
int __init ch6n_init_common_aee_common(void);
void __exit ch6n_exit_aed_aed_main(void);
void __exit ch6n_exit_aed_monitor_hang(void);
void __exit ch6n_exit_common_aee_common(void);
int __init ch6n_init_mtk_aee_0(void)
{
	int ret;
	ret = ch6n_init_aed_aed_main();
	if (ret)
		pr_err("ch6n_init_aed_aed_main failed %d\n", ret);
	ret = ch6n_init_aed_monitor_hang();
	if (ret)
		pr_err("ch6n_init_aed_monitor_hang failed %d\n", ret);
	ret = ch6n_init_common_aee_common();
	if (ret)
		pr_err("ch6n_init_common_aee_common failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_aee_0(void)
{
	ch6n_exit_common_aee_common();
	ch6n_exit_aed_monitor_hang();
	ch6n_exit_aed_aed_main();
}
