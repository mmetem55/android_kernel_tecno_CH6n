// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_v1_sspm_helper(void);
int __init ch6n_init_v1_sspm_reservedmem(void);
int __init ch6n_init_mtk_sspm_0(void)
{
	int ret;
	/* the helper needs the reserved memory base: look it up first */
	ret = ch6n_init_v1_sspm_reservedmem();
	if (ret)
		pr_err("ch6n_init_v1_sspm_reservedmem failed %d\n", ret);
	ret = ch6n_init_v1_sspm_helper();
	if (ret)
		pr_err("ch6n_init_v1_sspm_helper failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_sspm_0(void)
{
}
