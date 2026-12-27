// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_ComboA_msdc_partition(void);
int __init ch6n_init_ComboA_mtk_sd_misc(void);
int __init ch6n_init_ComboA_sd(void);
void __exit ch6n_exit_ComboA_mtk_sd_misc(void);
void __exit ch6n_exit_ComboA_sd(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_ComboA_mtk_sd_misc();
	if (ret)
		pr_err("ch6n_init_ComboA_mtk_sd_misc failed %d\n", ret);
	ret = ch6n_init_ComboA_sd();
	if (ret)
		pr_err("ch6n_init_ComboA_sd failed %d\n", ret);
	ret = ch6n_init_ComboA_msdc_partition();
	if (ret)
		pr_err("ch6n_init_ComboA_msdc_partition failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_ComboA_sd();
	ch6n_exit_ComboA_mtk_sd_misc();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
