// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_timesync_archcounter_timesync(void);
int __init ch6n_init_timesync_mtk_sys_timer(void);
int __init ch6n_init_mtk_timer_0(void)
{
	int ret;
	ret = ch6n_init_timesync_archcounter_timesync();
	if (ret)
		pr_err("ch6n_init_timesync_archcounter_timesync failed %d\n", ret);
	ret = ch6n_init_timesync_mtk_sys_timer();
	if (ret)
		pr_err("ch6n_init_timesync_mtk_sys_timer failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_timer_0(void)
{
}
