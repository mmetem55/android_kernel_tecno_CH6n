// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <asm/cpufeature.h>
#include <asm/sysreg.h>

/* system wide safe CTR_EL0, read by the assembly helpers (see cache-mtk-v8.S) */
u64 ch6n_sys_ctr;

static int __init ch6n_cache_v8_init(void)
{
	ch6n_sys_ctr = read_sanitised_ftr_reg(SYS_CTR_EL0);
	return 0;
}
module_init(ch6n_cache_v8_init);

/*
 * The assembly helpers are exported from C: Kbuild's symbol type generation for EXPORT_SYMBOL() in
 * .S files needs a prototype in asm/asm-prototypes.h, which is core code.
 */
extern char __enable_icache[];
extern char __disable_icache[];
extern char __enable_dcache[];
extern char __disable_dcache[];
extern char __enable_cache[];
extern char __disable_cache[];
extern char do_dcsw_op[];
extern char __inner_flush_dcache_all[];
extern char __inner_flush_dcache_L1[];
extern char __inner_flush_dcache_L2[];
extern char __inner_clean_dcache_all[];
extern char __inner_clean_dcache_L1[];
extern char __inner_clean_dcache_L2[];
extern char __inner_inv_dcache_all[];
extern char __inner_inv_dcache_L1[];
extern char __inner_inv_dcache_L2[];
extern char __disable_dcache__inner_flush_dcache_L1[];
extern char __disable_dcache__inner_flush_dcache_L1__inner_flush_dcache_L2[];
extern char __disable_dcache__inner_clean_dcache_L1__inner_clean_dcache_L2[];
extern char dis_D_inner_fL1L2[];
extern char dis_D_inner_flush_all[];
extern char __flush_dcache_user_area[];
extern char __clean_dcache_user_area[];
extern char __inval_dcache_user_area[];

EXPORT_SYMBOL(__enable_icache);
EXPORT_SYMBOL(__disable_icache);
EXPORT_SYMBOL(__enable_dcache);
EXPORT_SYMBOL(__disable_dcache);
EXPORT_SYMBOL(__enable_cache);
EXPORT_SYMBOL(__disable_cache);
EXPORT_SYMBOL(do_dcsw_op);
EXPORT_SYMBOL(__inner_flush_dcache_all);
EXPORT_SYMBOL(__inner_flush_dcache_L1);
EXPORT_SYMBOL(__inner_flush_dcache_L2);
EXPORT_SYMBOL(__inner_clean_dcache_all);
EXPORT_SYMBOL(__inner_clean_dcache_L1);
EXPORT_SYMBOL(__inner_clean_dcache_L2);
EXPORT_SYMBOL(__inner_inv_dcache_all);
EXPORT_SYMBOL(__inner_inv_dcache_L1);
EXPORT_SYMBOL(__inner_inv_dcache_L2);
EXPORT_SYMBOL(__disable_dcache__inner_flush_dcache_L1);
EXPORT_SYMBOL(__disable_dcache__inner_flush_dcache_L1__inner_flush_dcache_L2);
EXPORT_SYMBOL(__disable_dcache__inner_clean_dcache_L1__inner_clean_dcache_L2);
EXPORT_SYMBOL(dis_D_inner_fL1L2);
EXPORT_SYMBOL(dis_D_inner_flush_all);
EXPORT_SYMBOL(__flush_dcache_user_area);
EXPORT_SYMBOL(__clean_dcache_user_area);
EXPORT_SYMBOL(__inval_dcache_user_area);

MODULE_DESCRIPTION("MTK ARMv8 cache maintenance helpers (cache-mtk-v8.S)");
MODULE_LICENSE("GPL");
