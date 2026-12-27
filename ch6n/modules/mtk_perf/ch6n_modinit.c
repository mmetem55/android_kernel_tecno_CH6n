// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_lowmem_hint(void);
int __init ch6n_init_perf_tracker(void);
int __init ch6n_init_mtk_perf_0(void)
{
	int ret;
	ret = ch6n_init_lowmem_hint();
	if (ret)
		pr_err("ch6n_init_lowmem_hint failed %d\n", ret);
	ret = ch6n_init_perf_tracker();
	if (ret)
		pr_err("ch6n_init_perf_tracker failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_perf_0(void)
{
}

MODULE_IMPORT_NS("MINIDUMP");
