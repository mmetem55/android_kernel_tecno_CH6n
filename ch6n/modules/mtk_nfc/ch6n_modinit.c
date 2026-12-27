// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_st21nfc_st21nfc(void);
int __init ch6n_init_st54spi(void);
void __exit ch6n_exit_st21nfc_st21nfc(void);
void __exit ch6n_exit_st54spi(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_st21nfc_st21nfc();
	if (ret)
		pr_err("ch6n_init_st21nfc_st21nfc failed %d\n", ret);
	ret = ch6n_init_st54spi();
	if (ret)
		pr_err("ch6n_init_st54spi failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_st54spi();
	ch6n_exit_st21nfc_st21nfc();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
