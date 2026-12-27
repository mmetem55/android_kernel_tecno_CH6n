#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_eara_thermal_thermal_budget(void);
int __init ch6n_init_fpsgo_v3_fpsgo_main(void);
int __init ch6n_init_load_track_load_track(void);
int __init ch6n_init_observer_pob_main(void);
int __init ch6n_init_resym_rs_main(void);
int __init ch6n_init_perfmgr_main(void);
void __exit ch6n_exit_eara_thermal_thermal_budget(void);
void __exit ch6n_exit_fpsgo_v3_fpsgo_main(void);
void __exit ch6n_exit_load_track_load_track(void);
void __exit ch6n_exit_observer_pob_main(void);
void __exit ch6n_exit_resym_rs_main(void);
int __init ch6n_init_mtk_performance_1(void)
{
	int ret;
	/* stock link order (performance/Makefile): perfmgr_main sets up what fpsgo uses */
	ret = ch6n_init_perfmgr_main();
	if (ret)
		pr_err("ch6n_init_perfmgr_main failed %d\n", ret);
	ret = ch6n_init_observer_pob_main();
	if (ret)
		pr_err("ch6n_init_observer_pob_main failed %d\n", ret);
	ret = ch6n_init_resym_rs_main();
	if (ret)
		pr_err("ch6n_init_resym_rs_main failed %d\n", ret);
	ret = ch6n_init_fpsgo_v3_fpsgo_main();
	if (ret)
		pr_err("ch6n_init_fpsgo_v3_fpsgo_main failed %d\n", ret);
	ret = ch6n_init_eara_thermal_thermal_budget();
	if (ret)
		pr_err("ch6n_init_eara_thermal_thermal_budget failed %d\n", ret);
	ret = ch6n_init_load_track_load_track();
	if (ret)
		pr_err("ch6n_init_load_track_load_track failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_performance_1(void)
{
	ch6n_exit_resym_rs_main();
	ch6n_exit_observer_pob_main();
	ch6n_exit_load_track_load_track();
	ch6n_exit_fpsgo_v3_fpsgo_main();
	ch6n_exit_eara_thermal_thermal_budget();
}
