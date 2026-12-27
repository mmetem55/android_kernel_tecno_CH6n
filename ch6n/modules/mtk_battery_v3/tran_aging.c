// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion battery aging estimation ("tran_battery_aging", compatible "tran,chg_aging") and the
 * sale-tool coulomb accumulator.  Reconstructed from the CH6n stock image:
 *   battery_fg_aging @0xffffff8008bb1c5c, aging_uevent, tran_aging_probe @..bb21a4,
 *   show/store_{aging_fg,estimate_rate,aging_calculate,aging_reset,plug_times},
 *   saletool_fg_accumulative @..bb12a8.
 * Not ported here: tran_ctl_aging_capacity (charge control by aging mode) - see TASKS.md.
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/kernel.h>
#include <mt-plat/mtk_boot_common.h>
#include "../tranlog/tranlog.h"
#include "tran_aging_tables.h"

/* stock globals */
int tran_battery_aging_module = -1;	/* battery id 0..3, set by fg_custom_init_from_{header,dts} */
EXPORT_SYMBOL(tran_battery_aging_module);
int tran_q_diff;			/* DT "tran_Q_diff"[battery id] (stock @0xa13dd00) */
EXPORT_SYMBOL(tran_q_diff);
int tran_charger_type;			/* last mt_get_charger_type() (stock @0xa13de20) */
EXPORT_SYMBOL(tran_charger_type);

static int aging_debug = 2;
static int aging_module_val = -1;	/* DT battery_aging_moduleN */
static int estimate_rate = 1000;
static int aging_fg;
static int aging_calculate;
static int aging_reset;
static int plug_times;
static int last_cap;			/* @de1c */
static int acc_charge;			/* @de24 */
static int last_cap2;			/* @de28 */
static int soc_acc;			/* @de2c */
static int start_soc;			/* @de3c */
static int rate_flag;			/* @de40 */
static int last_soc = -1;		/* @e698 */
static struct device *aging_dev;

/* saletool state */
static int sale_last_c;			/* @ddd8 */
static int sale_ready = INT_MAX;	/* @ddec */
static int sale_acc;			/* @ddf0 */

static void aging_uevent(struct device *dev, int idx)
{
	static char *const ev[4] = { "BAT_AGING=1", "BAT_ESTIMATE=1", "BAT_CALCULATE=1", "BAT_PLUG_RESET=1" };
	char *envp[2];

	if (!dev || idx < 0 || idx > 3)
		return;
	envp[0] = ev[idx];
	envp[1] = NULL;
	if (kobject_uevent_env(&dev->kobj, KOBJ_CHANGE, envp))
		pr_err("tran_aging: uevent %d failed\n", idx);
}

void saletool_fg_accumulative(int coulomb)
{
	char name[32];
	int delta;

	if (get_boot_mode() != NORMAL_BOOT && get_boot_mode() != 7)
		return;
	if (sale_ready == INT_MAX)
		sale_ready = INT_MAX - 1;
	snprintf(name, sizeof(name), "fg_addition%d", sale_ready);
	delta = sale_last_c - coulomb;
	if (delta >= 1) {
		sale_acc += delta;
		tranlog_setnv_s32(name, delta, 2);
	}
	sale_last_c = coulomb;
}
EXPORT_SYMBOL(saletool_fg_accumulative);

static void aging_reset_accum(void)
{
	acc_charge = 0;
	soc_acc = 0;
	start_soc = 0;
}

/* temp: battery temperature, soc: percent, coulomb: fuel gauge counter */
void battery_fg_aging(int temp, int soc, int coulomb)
{
	int fg, delta, d;

	if (!aging_dev)
		return;

	fg = last_cap - coulomb;
	estimate_rate = 0;
	if (fg >= 1) {
		aging_fg = fg;
		if (fg >= 5001)
			rate_flag = 1;
		else
			aging_uevent(aging_dev, 0);
	}
	last_cap = coulomb;

	if (soc_acc + soc <= 70)		/* stock: not enough SOC span accumulated yet */
		return;
	if (temp - 20 >= 36) {			/* valid temperature window 20..55 */
		aging_reset_accum();
		return;
	}
	if (tran_charger_type) {		/* charger attached: restart */
		aging_reset_accum();
		return;
	}
	if (soc - 10 >= 81) {			/* valid SOC window 10..90 */
		aging_reset_accum();
		return;
	}
	if (!start_soc)
		start_soc = soc;

	delta = last_cap2 - coulomb;
	if (delta >= 1 && start_soc > soc)
		acc_charge += delta;
	last_cap2 = coulomb;

	if (last_soc != -1 && last_soc - soc > 0 && start_soc > soc)
		soc_acc += last_soc - soc;
	last_soc = soc;

	if (soc_acc < 61)
		return;

	d = tran_q_diff * 980 / 1000;
	estimate_rate = d ? (acc_charge * 1000 / d) / 6 : 0;
	if (estimate_rate >= 1001)
		estimate_rate = 1000;
	else if (estimate_rate <= 950 && rate_flag == 1)
		estimate_rate += 20;
	aging_uevent(aging_dev, 1);
	acc_charge = 0;
	soc_acc = 0;
}
EXPORT_SYMBOL(battery_fg_aging);

#define RO_RW_ATTR(name, var, nostore_msg)					\
static ssize_t name##_show(struct device *dev, struct device_attribute *a, char *buf) \
{ return sprintf(buf, "%d\n", var); }					\
static ssize_t name##_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n) \
{ return n; }

RO_RW_ATTR(aging_fg, aging_fg, "")
RO_RW_ATTR(estimate_rate, estimate_rate, "")
RO_RW_ATTR(plug_times, plug_times, "")

static ssize_t aging_calculate_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", aging_calculate);
}

/* store: x = aging counter, result = capacity table lookup (steps of 1 up to 500, beyond: -x/5) */
static ssize_t aging_calculate_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	unsigned long long x = 0;
	int m = aging_module_val;
	u32 v;

	aging_calculate = 0;
	if (!buf || !n || m < 0 || m > 3)
		return n;
	if (kstrtoull(buf, 10, &x))
		return n;
	if (x <= 500)
		v = tran_aging_tbl[m][x == 500 ? 499 : x];
	else
		v = tran_aging_tbl[m][499] - (u32)((x - 500) / 5);
	aging_calculate = v;
	aging_uevent(dev, 2);
	return n;
}

static ssize_t aging_reset_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", aging_reset);
}

/* store: capacity value -> aging counter (inverse of the table: binary search) */
static ssize_t aging_reset_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	unsigned long long x = 0;
	int m = aging_module_val, lo = 0, hi = 499, mid, res = -1, iter;
	u32 v;

	aging_reset = 0;
	if (!buf || !n || m < 0 || m > 3)
		return n;
	if (kstrtoull(buf, 10, &x))
		return n;
	v = (u32)x;
	if (tran_aging_tbl[m][499] > v) {
		res = (tran_aging_tbl[m][499] - v) * 5 + 500;
	} else {
		/* stock: binary search over the descending table, at most 500 rounds */
		u32 t = tran_aging_tbl[m][249];

		mid = 249;
		for (iter = 500; iter >= 2; iter--) {
			if (t > v)
				lo = mid;
			if (t < v)
				hi = mid;
			mid = (lo + hi) / 2;
			t = tran_aging_tbl[m][mid];
			if (t <= v) {
				if (t == v) {
					res = mid;
					break;
				}
			} else if (mid < 499 && tran_aging_tbl[m][mid + 1] < v) {
				res = mid;
				break;
			}
			if (hi <= lo)
				break;
		}
	}
	aging_reset = res;
	aging_uevent(dev, 3);
	return n;
}

static DEVICE_ATTR_RW(aging_fg);		/* AGING_FG */
static DEVICE_ATTR_RW(estimate_rate);		/* ESTIMATE_RATE */
static DEVICE_ATTR_RW(aging_calculate);		/* AGING_CALCULATE */
static DEVICE_ATTR_RW(aging_reset);		/* AGING_RESET */
static DEVICE_ATTR_RW(plug_times);		/* PLUG_TIMES */

static int tran_aging_probe(struct platform_device *pdev)
{
	static const char *const prop[4] = { "battery_aging_module0", "battery_aging_module1",
					     "battery_aging_module2", "battery_aging_module3" };
	int m = tran_battery_aging_module;
	int ret;

	device_create_file(&pdev->dev, &dev_attr_aging_fg);
	device_create_file(&pdev->dev, &dev_attr_estimate_rate);
	device_create_file(&pdev->dev, &dev_attr_aging_calculate);
	device_create_file(&pdev->dev, &dev_attr_aging_reset);
	device_create_file(&pdev->dev, &dev_attr_plug_times);

	if (m < 0 || m > 3)
		return -ENOMEM;		/* stock: -12 for an unknown module */
	ret = of_property_read_u32_array(pdev->dev.of_node, prop[m], &aging_module_val, 1);
	if (ret < 0)
		aging_module_val = 0;
	aging_dev = &pdev->dev;
	return 0;
}

static const struct of_device_id tran_aging_of_match[] = {
	{ .compatible = "tran,chg_aging" },
	{ }
};
MODULE_DEVICE_TABLE(of, tran_aging_of_match);

static struct platform_driver tran_aging_driver = {
	.probe = tran_aging_probe,
	.driver = { .name = "tran_battery_aging", .of_match_table = tran_aging_of_match },
};

int ch6n_tran_aging_init(void)
{
	return platform_driver_register(&tran_aging_driver);
}

void ch6n_tran_aging_exit(void)
{
	platform_driver_unregister(&tran_aging_driver);
}
