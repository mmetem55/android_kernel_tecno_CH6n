// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_smi_debug(void);
int __init ch6n_init_mtk_smi(void);
int __init ch6n_init_mtk_smi_drv_0(void)
{
	int ret;
	ret = ch6n_init_mtk_smi();
	if (ret)
		pr_err("ch6n_init_mtk_smi failed %d\n", ret);
	ret = ch6n_init_mtk_smi_debug();
	if (ret)
		pr_err("ch6n_init_mtk_smi_debug failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_smi_drv_0(void)
{
}
