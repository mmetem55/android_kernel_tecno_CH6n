// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_battery(void);
int ch6n_tran_aging_init(void);
void ch6n_tran_aging_exit(void);
int __init ch6n_init_mtk_gauge_class(void);
int __init ch6n_init_mtk_gauge_time_service(void);
void __exit ch6n_exit_mtk_battery(void);
void __exit ch6n_exit_mtk_gauge_class(void);
void __exit ch6n_exit_mtk_gauge_time_service(void);
int __init ch6n_init_mtk_battery_v3_0(void)
{
	int ret;
	ret = ch6n_init_mtk_battery();
	if (ret)
		pr_err("ch6n_init_mtk_battery failed %d\n", ret);
	/* ch6n_init_mtk_gauge_class() is called earlier, from mtk_platform */
	ret = ch6n_init_mtk_gauge_time_service();
	if (ret)
		pr_err("ch6n_init_mtk_gauge_time_service failed %d\n", ret);
	ret = ch6n_tran_aging_init();
	if (ret)
		pr_err("ch6n_tran_aging_init failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_battery_v3_0(void)
{
	ch6n_tran_aging_exit();
	ch6n_exit_mtk_gauge_time_service();
	ch6n_exit_mtk_gauge_class();
	ch6n_exit_mtk_battery();
}
