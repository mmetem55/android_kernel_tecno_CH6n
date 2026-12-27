// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <mt-plat/mtk_wd_api.h>
void ch6n_set_wd_provider(int (*provider)(struct wd_api **obj));
int __init ch6n_init_wdk_wd_api(void);
int __init ch6n_init_wdk_wd_common_drv(void);
int __init ch6n_init_wdt_common_wdt_v2_mtk_wdt_v2(void);
void __exit ch6n_exit_wdt_common_wdt_v2_mtk_wdt_v2(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_wdk_wd_api();
	if (ret)
		pr_err("ch6n_init_wdk_wd_api failed %d\n", ret);
	ret = ch6n_init_wdk_wd_common_drv();
	if (ret)
		pr_err("ch6n_init_wdk_wd_common_drv failed %d\n", ret);
	ret = ch6n_init_wdt_common_wdt_v2_mtk_wdt_v2();
	if (ret)
		pr_err("ch6n_init_wdt_common_wdt_v2_mtk_wdt_v2 failed %d\n", ret);
	/* used by suspend (SPM) to hand the watchdog over to the sleep firmware */
	ch6n_set_wd_provider(get_wd_api);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_set_wd_provider(NULL);
	ch6n_exit_wdt_common_wdt_v2_mtk_wdt_v2();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
