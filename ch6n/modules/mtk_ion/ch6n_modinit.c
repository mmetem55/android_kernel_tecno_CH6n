#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>

int ch6n_mdb_init(void);
void ch6n_mdb_exit(void);

int __init ch6n_init_mtk_ion_1(void)
{
	int ret = ch6n_mdb_init();

	if (ret)
		pr_err("ch6n_mdb_init failed %d\n", ret);
	return 0;
}

void __exit ch6n_exit_mtk_ion_1(void)
{
	ch6n_mdb_exit();
}
