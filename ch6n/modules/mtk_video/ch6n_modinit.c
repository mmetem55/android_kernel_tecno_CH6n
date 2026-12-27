#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_dispsys_ddp_drv(void);
int __init ch6n_init_mt6768_videox_mtk_disp_mgr(void);
int __init ch6n_init_mt6768_videox_mtkfb(void);
int __init ch6n_init_mt6768_dispsys_ddp_drv_2(void);
int __init ch6n_init_mt6768_videox_mtkfb_2(void);
void __exit ch6n_exit_mt6768_dispsys_ddp_drv(void);
void __exit ch6n_exit_mt6768_videox_mtk_disp_mgr(void);
void __exit ch6n_exit_mt6768_videox_mtkfb(void);
int __init ch6n_init_mtk_video_1(void)
{
	int ret;
	ret = ch6n_init_mt6768_dispsys_ddp_drv();
	if (ret)
		pr_err("ch6n_init_mt6768_dispsys_ddp_drv failed %d\n", ret);
	ret = ch6n_init_mt6768_videox_mtk_disp_mgr();
	if (ret)
		pr_err("ch6n_init_mt6768_videox_mtk_disp_mgr failed %d\n", ret);
	ret = ch6n_init_mt6768_videox_mtkfb();
	if (ret)
		pr_err("ch6n_init_mt6768_videox_mtkfb failed %d\n", ret);
	ret = ch6n_init_mt6768_videox_mtkfb_2();
	if (ret)
		pr_err("ch6n_init_mt6768_videox_mtkfb_2 failed %d\n", ret);
	ret = ch6n_init_mt6768_dispsys_ddp_drv_2();
	if (ret)
		pr_err("ch6n_init_mt6768_dispsys_ddp_drv_2 failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_video_1(void)
{
	ch6n_exit_mt6768_videox_mtkfb();
	ch6n_exit_mt6768_videox_mtk_disp_mgr();
	ch6n_exit_mt6768_dispsys_ddp_drv();
}

MODULE_IMPORT_NS("ANDROID_GKI_VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver");
