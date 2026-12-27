#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_vcodec_dec_drv(void);
int __init ch6n_init_mtk_vcodec_enc_drv(void);
void __exit ch6n_exit_mtk_vcodec_dec_drv(void);
void __exit ch6n_exit_mtk_vcodec_enc_drv(void);
int __init ch6n_init_mtk_vcodec_0(void)
{
	int ret;
	ret = ch6n_init_mtk_vcodec_dec_drv();
	if (ret)
		pr_err("ch6n_init_mtk_vcodec_dec_drv failed %d\n", ret);
	ret = ch6n_init_mtk_vcodec_enc_drv();
	if (ret)
		pr_err("ch6n_init_mtk_vcodec_enc_drv failed %d\n", ret);
	return 0;
}
void __exit ch6n_exit_mtk_vcodec_0(void)
{
	ch6n_exit_mtk_vcodec_enc_drv();
	ch6n_exit_mtk_vcodec_dec_drv();
}

MODULE_IMPORT_NS("DMA_BUF");
