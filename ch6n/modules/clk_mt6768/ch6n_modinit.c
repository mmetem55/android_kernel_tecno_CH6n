#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_clk_mt6768(void);
int __init ch6n_init_clkdbg(void);
void ch6n_clk_provider_driver_exit(void);
int __init ch6n_init_clk_mt6768_2(void)
{
	int ret;
	ret = ch6n_init_clk_mt6768();
	if (ret)
		pr_err("ch6n_init_clk_mt6768 failed %d\n", ret);
	ret = ch6n_init_clkdbg();
	if (ret)
		pr_err("ch6n_init_clkdbg failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_clk_mt6768_2(void)
{
	ch6n_clk_provider_driver_exit();
}
