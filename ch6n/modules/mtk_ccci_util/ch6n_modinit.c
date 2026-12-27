// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_ccci_util_lib_fo(void);
int __init ch6n_init_ccci_util_lib_main(void);
int __init ch6n_init_mtk_ccci_util_0(void)
{
	int ret;
	ret = ch6n_init_ccci_util_lib_main();
	if (ret)
		pr_err("ch6n_init_ccci_util_lib_main failed %d\n", ret);
	ret = ch6n_init_ccci_util_lib_fo();
	if (ret)
		pr_err("ch6n_init_ccci_util_lib_fo failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_ccci_util_0(void)
{
}
