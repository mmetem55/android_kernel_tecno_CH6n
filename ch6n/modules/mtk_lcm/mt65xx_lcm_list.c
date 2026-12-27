// SPDX-License-Identifier: GPL-2.0
/*
 * CH6n LCM list: the stock image links exactly two panels (CONFIG_CUSTOM_KERNEL_LCM) plus this list.
 * The 4.14 selene list (dozens of unrelated panels, lcm_common/lcm_gpio/lcm_i2c/lcm_pmic/ocp2131) is not part
 * of the CH6n image (none of its symbols are in the stock kallsyms), so it is gone.
 */
#include <linux/module.h>
#include <linux/i2c.h>
#include "mt65xx_lcm_list.h"
#include <lcm_drv.h>

enum LCM_DSI_MODE_CON lcm_dsi_mode;
EXPORT_SYMBOL(lcm_dsi_mode);

/* "lcm status value" of the LK videolfb tag, set by mtk_video (mtkfb.c) */
unsigned int lcm_status_value;
EXPORT_SYMBOL(lcm_status_value);

/* sm5109 bias IC i2c client, set by the panels' i2c driver */
struct i2c_client *lcm_i2c_client;
EXPORT_SYMBOL(lcm_i2c_client);

/* touch gesture keep-alive flag (set by the touch driver): keeps the panel supply on in suspend */
int tran_gesture_fun_enable;
EXPORT_SYMBOL(tran_gesture_fun_enable);

extern struct LCM_DRIVER nt36672c_fhdp_dsi_vdo_dsc_hx_sharp_ch6n_lcm_drv;
extern struct LCM_DRIVER nt36672c_fhdp_dsi_vdo_dsc_tm_tm_ch6n_lcm_drv;

struct LCM_DRIVER *lcm_driver_list[] = {
	&nt36672c_fhdp_dsi_vdo_dsc_hx_sharp_ch6n_lcm_drv,
	&nt36672c_fhdp_dsi_vdo_dsc_tm_tm_ch6n_lcm_drv,
};
EXPORT_SYMBOL(lcm_driver_list);

unsigned int lcm_count = ARRAY_SIZE(lcm_driver_list);
EXPORT_SYMBOL(lcm_count);

int ch6n_init_lcm_hx_sharp(void);
void ch6n_exit_lcm_hx_sharp(void);
int ch6n_init_lcm_tm_tm(void);
void ch6n_exit_lcm_tm_tm(void);

static int __init ch6n_lcm_init(void)
{
	/* both panels register the same sm5109 i2c driver name: the second add is rejected like on stock */
	ch6n_init_lcm_hx_sharp();
	ch6n_init_lcm_tm_tm();
	return 0;
}

static void __exit ch6n_lcm_exit(void)
{
	ch6n_exit_lcm_tm_tm();
	ch6n_exit_lcm_hx_sharp();
}

module_init(ch6n_lcm_init);
module_exit(ch6n_lcm_exit);
MODULE_LICENSE("GPL");
