// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_spi_mt65xx_dev(void);
int __init ch6n_init_spi_mt65xx(void);
void __exit ch6n_exit_spi_mt65xx_dev(void);
void __exit ch6n_exit_spi_mt65xx(void);
static int __init ch6n_modinit(void)
{
	int ret;
	ret = ch6n_init_spi_mt65xx_dev();
	if (ret)
		pr_err("ch6n_init_spi_mt65xx_dev failed %d\n", ret);
	ret = ch6n_init_spi_mt65xx();
	if (ret)
		pr_err("ch6n_init_spi_mt65xx failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
	ch6n_exit_spi_mt65xx();
	ch6n_exit_spi_mt65xx_dev();
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
