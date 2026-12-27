#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_src_mtk_cpufreq_hybrid(void);
int __init ch6n_init_src_mtk_cpufreq_main(void);
void __exit ch6n_exit_src_mtk_cpufreq_main(void);
int __init ch6n_init_mtk_cpufreq_1(void)
{
	int ret;
	ret = ch6n_init_src_mtk_cpufreq_hybrid();
	if (ret)
		pr_err("ch6n_init_src_mtk_cpufreq_hybrid failed %d\n", ret);
	ret = ch6n_init_src_mtk_cpufreq_main();
	if (ret)
		pr_err("ch6n_init_src_mtk_cpufreq_main failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_cpufreq_1(void)
{
	ch6n_exit_src_mtk_cpufreq_main();
}
