#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_cputopo(void);
int __init ch6n_init_eas_plus(void);
int __init ch6n_init_rq_stats(void);
int __init ch6n_init_sched_ctl(void);
int tran_monitor_init(void);
void tran_monitor_exit(void);
int __init ch6n_init_mtk_sched_1(void)
{
	int ret;
	ret = ch6n_init_cputopo();
	if (ret)
		pr_err("ch6n_init_cputopo failed %d\n", ret);
	ret = ch6n_init_eas_plus();
	if (ret)
		pr_err("ch6n_init_eas_plus failed %d\n", ret);
	ret = ch6n_init_rq_stats();
	if (ret)
		pr_err("ch6n_init_rq_stats failed %d\n", ret);
	ret = ch6n_init_sched_ctl();
	if (ret)
		pr_err("ch6n_init_sched_ctl failed %d\n", ret);
	ret = tran_monitor_init();
	if (ret)
		pr_err("tran_monitor_init failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_sched_1(void)
{
	tran_monitor_exit();
}
MODULE_IMPORT_NS("ANDROID_GKI_VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver");
