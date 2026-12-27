/*
 * Copyright (C) 2017 MediaTek Inc.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>

#include "../_inc/drivers_misc_mediatek_base_power_include/mtk_spm.h" /* ch6n: was <mtk_spm.h> */
#include "mtk_sleep_internal.h"

static bool spm_drv_init;

bool mtk_spm_drv_ready(void)
{
	return spm_drv_init;
}

static int __init mtk_sleep_init(void)
{
	int ret = -1;

#if !defined(CONFIG_FPGA_EARLY_PORTING)
	slp_module_init();
	ret = mtk_spm_init();
#endif
	spm_drv_init = !ret;
	return 0;
}
int __init ch6n_init_common_mtk_sleep_init(void) { return mtk_sleep_init(); }


MODULE_LICENSE("GPL");
