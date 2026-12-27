// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mtk_btcvsd(void);
int __init ch6n_init_mtk_sp_spk_amp(void);
int __init ch6n_init_mtk_usip(void);
void __exit ch6n_exit_mtk_btcvsd(void);
void __exit ch6n_exit_mtk_sp_spk_amp(void);
void __exit ch6n_exit_mtk_usip(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mtk_btcvsd();
	if (ret)
		pr_err("ch6n_init_mtk_btcvsd failed %d\n", ret);
	ret = ch6n_init_mtk_sp_spk_amp();
	if (ret)
		pr_err("ch6n_init_mtk_sp_spk_amp failed %d\n", ret);
	ret = ch6n_init_mtk_usip();
	if (ret)
		pr_err("ch6n_init_mtk_usip failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_mtk_usip();
	ch6n_exit_mtk_sp_spk_amp();
	ch6n_exit_mtk_btcvsd();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
