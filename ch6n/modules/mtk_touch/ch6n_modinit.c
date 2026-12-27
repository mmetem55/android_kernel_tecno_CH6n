// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_NT36xxx_HOSTDL_SPI_nt36xxx(void);
int __init ch6n_init_mtk_tpd(void);
int __init ch6n_init_tpd_debug(void);
void __exit ch6n_exit_NT36xxx_HOSTDL_SPI_nt36xxx(void);
void __exit ch6n_exit_mtk_tpd(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mtk_tpd();
	if (ret)
		pr_err("ch6n_init_mtk_tpd failed %d\n", ret);
	ret = ch6n_init_tpd_debug();
	if (ret)
		pr_err("ch6n_init_tpd_debug failed %d\n", ret);
	/* tpd core first: the NVT driver registers itself with it (stock: nvt_driver_init -> tpd_driver_add) */
	ret = ch6n_init_NT36xxx_HOSTDL_SPI_nt36xxx();
	if (ret)
		pr_err("ch6n_init_NT36xxx_HOSTDL_SPI_nt36xxx failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_NT36xxx_HOSTDL_SPI_nt36xxx();
	ch6n_exit_mtk_tpd();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("ANDROID_GKI_VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver");
