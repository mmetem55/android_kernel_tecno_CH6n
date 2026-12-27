#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_bridge_cmdq_bdg_mailbox(void);
int __init ch6n_init_mdp_sync_mdp_fence(void);
int __init ch6n_init_v3_cmdq_driver(void);
int __init ch6n_init_v3_cmdq_helper_ext(void);
int __init ch6n_init_v3_cmdq_sec(void);
void __exit ch6n_exit_v3_cmdq_driver(void);
int __init ch6n_init_mtk_cmdq_2(void)
{
	int ret;
	ret = ch6n_init_bridge_cmdq_bdg_mailbox();
	if (ret)
		pr_err("ch6n_init_bridge_cmdq_bdg_mailbox failed %d\n", ret);
	ret = ch6n_init_mdp_sync_mdp_fence();
	if (ret)
		pr_err("ch6n_init_mdp_sync_mdp_fence failed %d\n", ret);
	/*
	 * ch6n: cmdq_sec is arch_initcall on stock, the driver subsys_initcall.
	 * The driver stops registering GCE channels at the first secure one it
	 * cannot get, which leaves no thread for MDP.
	 */
	ret = ch6n_init_v3_cmdq_sec();
	if (ret)
		pr_err("ch6n_init_v3_cmdq_sec failed %d\n", ret);
	ret = ch6n_init_v3_cmdq_driver();
	if (ret)
		pr_err("ch6n_init_v3_cmdq_driver failed %d\n", ret);
	ret = ch6n_init_v3_cmdq_helper_ext();
	if (ret)
		pr_err("ch6n_init_v3_cmdq_helper_ext failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_cmdq_2(void)
{
	ch6n_exit_v3_cmdq_driver();
}
