// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_pd_adapter(void);
int __init ch6n_init_rt9471(void);
int __init ch6n_init_adapter_class(void);
int __init ch6n_init_charger_class(void);
int __init ch6n_init_mtk_charger(void);
int __init ch6n_init_mtk_chg_type_det(void);
int ch6n_tran_battery_init(void);
void ch6n_tran_battery_exit(void);
void __exit ch6n_exit_mtk_pd_adapter(void);
void __exit ch6n_exit_rt9471(void);
void __exit ch6n_exit_adapter_class(void);
void __exit ch6n_exit_charger_class(void);
void __exit ch6n_exit_mtk_charger(void);
void __exit ch6n_exit_mtk_chg_type_det(void);
int __init ch6n_init_mtk_charger_0(void)
{
	int ret;
	ret = ch6n_init_adapter_class();
	if (ret)
		pr_err("ch6n_init_adapter_class failed %d\n", ret);
	ret = ch6n_init_charger_class();
	if (ret)
		pr_err("ch6n_init_charger_class failed %d\n", ret);
	ret = ch6n_init_mtk_chg_type_det();
	if (ret)
		pr_err("ch6n_init_mtk_chg_type_det failed %d\n", ret);
	ret = ch6n_init_mtk_pd_adapter();
	if (ret)
		pr_err("ch6n_init_mtk_pd_adapter failed %d\n", ret);
	ret = ch6n_init_rt9471();
	if (ret)
		pr_err("ch6n_init_rt9471 failed %d\n", ret);
	ret = ch6n_init_mtk_charger();
	if (ret)
		pr_err("ch6n_init_mtk_charger failed %d\n", ret);
	ret = ch6n_tran_battery_init();
	if (ret)
		pr_err("ch6n_tran_battery_init failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_charger_0(void)
{
	ch6n_tran_battery_exit();
	ch6n_exit_mtk_chg_type_det();
	ch6n_exit_mtk_charger();
	ch6n_exit_charger_class();
	ch6n_exit_adapter_class();
	ch6n_exit_rt9471();
	ch6n_exit_mtk_pd_adapter();
}
