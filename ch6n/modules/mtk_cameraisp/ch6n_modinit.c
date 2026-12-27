// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_dpe_mt6768_camera_dpe(void);
int __init ch6n_init_fdvt_3_5_camera_fdvt(void);
int __init ch6n_init_rsc_engine_request(void);
int __init ch6n_init_src_mt6768_camera_isp(void);
void __exit ch6n_exit_dpe_mt6768_camera_dpe(void);
void __exit ch6n_exit_fdvt_3_5_camera_fdvt(void);
void __exit ch6n_exit_rsc_engine_request(void);
void __exit ch6n_exit_src_mt6768_camera_isp(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_dpe_mt6768_camera_dpe();
	if (ret)
		pr_err("ch6n_init_dpe_mt6768_camera_dpe failed %d\n", ret);
	ret = ch6n_init_fdvt_3_5_camera_fdvt();
	if (ret)
		pr_err("ch6n_init_fdvt_3_5_camera_fdvt failed %d\n", ret);
	ret = ch6n_init_rsc_engine_request();
	if (ret)
		pr_err("ch6n_init_rsc_engine_request failed %d\n", ret);
	ret = ch6n_init_src_mt6768_camera_isp();
	if (ret)
		pr_err("ch6n_init_src_mt6768_camera_isp failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_src_mt6768_camera_isp();
	ch6n_exit_rsc_engine_request();
	ch6n_exit_fdvt_3_5_camera_fdvt();
	ch6n_exit_dpe_mt6768_camera_dpe();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
