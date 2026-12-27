// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_mt6768_afe_pcm(void);
int __init ch6n_init_mt6768_mt6358(void);
void __exit ch6n_exit_mt6768_afe_pcm(void);
void __exit ch6n_exit_mt6768_mt6358(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_mt6768_afe_pcm();
	if (ret)
		pr_err("ch6n_init_mt6768_afe_pcm failed %d\n", ret);
	ret = ch6n_init_mt6768_mt6358();
	if (ret)
		pr_err("ch6n_init_mt6768_mt6358 failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_mt6768_mt6358();
	ch6n_exit_mt6768_afe_pcm();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
