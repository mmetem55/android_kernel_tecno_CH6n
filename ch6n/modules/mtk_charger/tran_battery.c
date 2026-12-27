// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion "tran_battery" platform driver (compatible "tran,chg_fun").
 * Reconstructed from the CH6n stock image (tran_battery_probe @0xffffff8008baff90 and helpers).
 * Implemented from the disassembly: DT tuning properties, pinctrl states, the sysfs knobs
 * tran_cam / tran_bat_temp / pcb_thermal_debug / OTG_CTL, the OTG helpers and the 5 % OTG-close
 * power-supply notifier.  Not reproduced yet: the six MTK battery attributes the stock probe also
 * creates (BATTERY_QMAX, Charging_CallState, CHG_CAPACITY_TEST, fg_coulomb, Pump_Express_*), the
 * charge-algorithm hooks that consume pcb/jeita limits, and tran_get_cv_comp.
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/pinctrl/consumer.h>
#include <linux/power_supply.h>
#include <linux/device.h>
#include <linux/kernel.h>
#include <mt-plat/charger_class.h>
#include <mt-plat/mtk_boot_common.h>
#include <mt-plat/mtk_battery.h>
#include <mt-plat/mtk_thermal_monitor.h>
#include "mtk_charger_intf.h"
#include "mtk_pe_intf.h"
#include "mtk_pe20_intf.h"

extern int tran_q_diff;			/* provided by mtk_battery_v3 */
extern int gauge_get_coulomb(void);
extern struct charger_manager *tran_get_pinfo(void);

struct charger_device *tran_primary_chg;
EXPORT_SYMBOL(tran_primary_chg);
static u8 tran_otg_ctl;			/* stock byte @+3332 */
static int tran_bat_temp_dbg;
static u32 tran_pcb_dbg[5];		/* pcb_thermal_debug "[a,b,c,d,e]" */
static u32 tran_pcb_dbg_en;

/* DT tuning (stock reads these into globals) */
static bool tran_en_lcd_on_tml, tran_enable_pcb_tml;
static u32 tran_pcb_temp_step_one[2], tran_pcb_cur_step_one[2];
static u32 tran_pcb_temp_step_two[2], tran_pcb_cur_step_two[2];
static u32 tran_pcb_min_chg_cur;
static u32 tran_jeita_chg_cur[5], tran_jeita_input_cur[5];

/* OTG state flag owned by the charger/OTG driver (stock global @0xffffff8009decbd4) */
int tran_otg_state;
EXPORT_SYMBOL(tran_otg_state);

bool tran_get_otg_state(void)
{
	return tran_otg_state != 0;
}
EXPORT_SYMBOL(tran_get_otg_state);

/* software OTG close: only outside normal-boot restrictions when OTG_CTL is 0 */
int tran_sw_close_otg(struct charger_device *chg)
{
	if (tran_otg_ctl || get_boot_mode() != NORMAL_BOOT)
		return 0;
	charger_dev_enable_otg(chg, false);
	return 1;
}
EXPORT_SYMBOL(tran_sw_close_otg);

void tran_bat_5per_close_otg(struct charger_device *chg)
{
	if (get_boot_mode() == NORMAL_BOOT && charger_dev_get_boost_status(chg) == 1) {
		charger_dev_enable_otg(chg, false);
		charger_dev_enable(chg, true);
	}
}
EXPORT_SYMBOL(tran_bat_5per_close_otg);

static int tran_5per_close_otg_callback(struct notifier_block *nb, unsigned long ev, void *data)
{
	struct power_supply *psy = data;
	union power_supply_propval val;
	struct charger_device *chg = get_charger_by_name("primary_chg");

	if (!chg)
		return -1;
	if (strcmp(psy->desc->name, "battery"))
		return 0;
	if (power_supply_get_property(psy, POWER_SUPPLY_PROP_CAPACITY, &val))
		return 0;
	if (val.intval <= 5)
		tran_bat_5per_close_otg(chg);
	return 0;
}

static struct notifier_block tran_psy_nb = { .notifier_call = tran_5per_close_otg_callback };

static ssize_t tran_cam_show(struct device *dev, struct device_attribute *a, char *buf)
{
	int t = mtk_thermal_get_temp(9);

	if (t == -127000)
		t = 0;
	return sprintf(buf, "%u\n", t > 51999);
}
static ssize_t tran_cam_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	return n;
}

static ssize_t tran_bat_temp_show(struct device *dev, struct device_attribute *a, char *buf)
{
	int bt = battery_get_bat_temperature();

	return sprintf(buf, "%d\n", bt != -127 && bt < 1);
}
static ssize_t tran_bat_temp_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	unsigned int v;

	if (!kstrtouint(buf, 10, &v))
		tran_bat_temp_dbg = v;
	return n;
}

static ssize_t pcb_thermal_debug_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "[%d,%d,%d,%d,%d]", tran_pcb_dbg[0], tran_pcb_dbg[1], tran_pcb_dbg[2],
		       tran_pcb_dbg[3], tran_pcb_dbg[4]);
}
static ssize_t pcb_thermal_debug_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	if (sscanf(buf, "[%d,%d,%d,%d,%d]", &tran_pcb_dbg[0], &tran_pcb_dbg[1], &tran_pcb_dbg[2],
		   &tran_pcb_dbg[3], &tran_pcb_dbg[4]) != 5)
		return n;
	tran_pcb_dbg_en = 1;
	return n;
}

static ssize_t OTG_CTL_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%u\n", tran_otg_ctl);
}
static ssize_t OTG_CTL_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	unsigned int v;

	if (kstrtouint(buf, 10, &v))
		return n;
	if (get_boot_mode() != NORMAL_BOOT)
		return n;	/* stock skips the update in factory/meta boot modes */
	tran_otg_ctl = v != 0;
	if (!tran_otg_ctl && tran_primary_chg)
		charger_dev_enable_otg(tran_primary_chg, false);
	return n;
}

static DEVICE_ATTR_RW(tran_cam);
static DEVICE_ATTR_RW(tran_bat_temp);
static DEVICE_ATTR_RW(pcb_thermal_debug);
static DEVICE_ATTR_RW(OTG_CTL);


/* stock "CHG_CAPACITY_TEST" mode (@0xa13dce0): 2 monkey, 3 force off, 4 exhibition, 5/6 force hz/on */
static int tran_chg_capacity_test;
static int tran_aging_state;			/* stock @0xa13dce8: 1 = charging stopped (aging cap) */
static int tran_charging_callstate;		/* "Charging_CallState" */

static bool tran_bm_is_factory(void)
{
	unsigned int bm = get_boot_mode();

	return bm <= 6 && ((1U << bm) & 0x72);	/* META, FACTORY, ADVMETA, ATE_FACTORY */
}

static void tran_aging_apply(struct charger_device *dev)
{
	charger_dev_enable(dev, tran_aging_state == 0);
	charger_dev_enable_hz(dev, tran_aging_state != 0);
}

/* stock tran_ctl_aging_capacity(): charge enable gate driven by CHG_CAPACITY_TEST and UI soc */
int tran_ctl_aging_capacity(struct charger_device *dev, bool en)
{
	int soc = battery_get_uisoc();

	switch (tran_chg_capacity_test) {
	case 2:
		if (tran_bm_is_factory())
			tran_aging_state = 1;
		else if (soc >= 75)
			tran_aging_state = 1;
		else if (soc <= 70)
			tran_aging_state = 0;
		tran_aging_apply(dev);
		break;
	case 4:
		if (!tran_bm_is_factory() && soc >= 100)
			tran_aging_state = 1;
		else if (!tran_bm_is_factory() && soc <= 60)
			tran_aging_state = 0;
		tran_aging_apply(dev);
		break;
	case 5:
		charger_dev_enable(dev, false);
		charger_dev_enable_hz(dev, true);
		break;
	case 6:
		charger_dev_enable(dev, true);
		charger_dev_enable_hz(dev, false);
		break;
	default:			/* 3 and everything else: pass the request through */
		tran_aging_state = 0;
		charger_dev_enable(dev, en);
		break;
	}
	return 0;
}
EXPORT_SYMBOL(tran_ctl_aging_capacity);

/* stock tran_get_cv_comp(): IR compensation, only for a standard charger without PD (APDO) */
int tran_get_cv_comp(struct charger_manager *info, u32 cv)
{
	int ma, comp;

	if ((info->pd_type & ~1) == 4 || info->chr_type != STANDARD_CHARGER)
		return cv;
	ma = battery_get_bat_current() / 10;
	if (ma < 0)
		ma = 0;
	comp = ma * info->data.r_bat_comp;
	if (comp > info->data.v_comp_max)
		comp = info->data.v_comp_max;
	return cv + comp;
}
EXPORT_SYMBOL(tran_get_cv_comp);

static ssize_t BATTERY_QMAX_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", tran_q_diff);
}
static ssize_t BATTERY_QMAX_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	return n;
}
static ssize_t Charging_CallState_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%u\n", tran_charging_callstate);
}
static ssize_t Charging_CallState_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	if (kstrtouint(buf, 10, &tran_charging_callstate))
		return n;
	return n;
}
static ssize_t CHG_CAPACITY_TEST_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", tran_chg_capacity_test);
}
static ssize_t CHG_CAPACITY_TEST_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	unsigned int v;
	struct charger_manager *info;

	if (kstrtouint(buf, 10, &v))
		return n;
	tran_chg_capacity_test = v;
	if (v == 6) {			/* force charging: re-run every fast-charge detection */
		info = tran_get_pinfo();
		if (!IS_ERR_OR_NULL(info)) {
			mtk_pe20_set_to_check_chr_type(info, true);
			mtk_pe_set_to_check_chr_type(info, true);
			mtk_hvdcp20_set_to_check_chr_type(info, true);
			mtk_tc30_set_to_check_chr_type(info, true);
		}
	}
	return n;
}
static ssize_t fg_coulomb_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", gauge_get_coulomb());
}
static ssize_t fg_coulomb_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	return n;
}
static ssize_t Pump_Express_VCharger_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", battery_get_vbus());
}
static ssize_t Pump_Express_VCharger_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	return n;
}
static ssize_t Pump_Express_ICharger_show(struct device *dev, struct device_attribute *a, char *buf)
{
	return sprintf(buf, "%d\n", battery_get_bat_current_mA() / 10);
}
static ssize_t Pump_Express_ICharger_store(struct device *dev, struct device_attribute *a, const char *buf, size_t n)
{
	return n;
}
static DEVICE_ATTR_RW(BATTERY_QMAX);
static DEVICE_ATTR_RW(Charging_CallState);
static DEVICE_ATTR_RW(CHG_CAPACITY_TEST);
static DEVICE_ATTR_RW(fg_coulomb);
static DEVICE_ATTR_RW(Pump_Express_VCharger);
static DEVICE_ATTR_RW(Pump_Express_ICharger);

static void tran_read_dt(struct device_node *np)
{
	tran_en_lcd_on_tml = of_find_property(np, "en_lcd_on_tml", NULL);
	tran_enable_pcb_tml = of_find_property(np, "enable_pcb_tml", NULL);
	of_property_read_u32_array(np, "pcb_temp_step_one", tran_pcb_temp_step_one, 2);
	of_property_read_u32_array(np, "pcb_cur_step_one", tran_pcb_cur_step_one, 2);
	of_property_read_u32_array(np, "pcb_temp_step_two", tran_pcb_temp_step_two, 2);
	of_property_read_u32_array(np, "pcb_cur_step_two", tran_pcb_cur_step_two, 2);
	of_property_read_u32(np, "pcb_min_chg_cur", &tran_pcb_min_chg_cur);
	of_property_read_u32(np, "jeita_below_t0_chg_cur", &tran_jeita_chg_cur[0]);
	of_property_read_u32(np, "jeita_t0_to_t1_chg_cur", &tran_jeita_chg_cur[1]);
	of_property_read_u32(np, "jeita_t2_to_t3_chg_cur", &tran_jeita_chg_cur[2]);
	of_property_read_u32(np, "jeita_t3_to_t4_chg_cur", &tran_jeita_chg_cur[3]);
	of_property_read_u32(np, "jeita_above_t4_chg_cur", &tran_jeita_chg_cur[4]);
	of_property_read_u32(np, "jeita_below_t0_input_cur", &tran_jeita_input_cur[0]);
	of_property_read_u32(np, "jeita_t0_to_t1_input_cur", &tran_jeita_input_cur[1]);
	of_property_read_u32(np, "jeita_t2_to_t3_input_cur", &tran_jeita_input_cur[2]);
	of_property_read_u32(np, "jeita_t3_to_t4_input_cur", &tran_jeita_input_cur[3]);
	of_property_read_u32(np, "jeita_above_t4_input_cur", &tran_jeita_input_cur[4]);
}

static int tran_battery_probe(struct platform_device *pdev)
{
	struct pinctrl *pc;
	static const char * const st[] = { "meta_gpio_init", "meta_gpio_low", "meta_gpio_high",
					   "otg_gpio_init", "otg_gpio_low", "otg_gpio_high" };
	int i;

	device_create_file(&pdev->dev, &dev_attr_BATTERY_QMAX);
	device_create_file(&pdev->dev, &dev_attr_Charging_CallState);
	device_create_file(&pdev->dev, &dev_attr_CHG_CAPACITY_TEST);
	device_create_file(&pdev->dev, &dev_attr_fg_coulomb);
	device_create_file(&pdev->dev, &dev_attr_Pump_Express_VCharger);
	device_create_file(&pdev->dev, &dev_attr_Pump_Express_ICharger);
	device_create_file(&pdev->dev, &dev_attr_tran_cam);
	device_create_file(&pdev->dev, &dev_attr_tran_bat_temp);
	device_create_file(&pdev->dev, &dev_attr_pcb_thermal_debug);
	device_create_file(&pdev->dev, &dev_attr_OTG_CTL);

	tran_primary_chg = get_charger_by_name("primary_chg");
	tran_read_dt(pdev->dev.of_node);

	pc = devm_pinctrl_get(&pdev->dev);
	if (!IS_ERR(pc)) {
		for (i = 0; i < ARRAY_SIZE(st); i++)
			if (IS_ERR(pinctrl_lookup_state(pc, st[i])))
				dev_info(&pdev->dev, "pinctrl state %s missing\n", st[i]);
	}
	power_supply_reg_notifier(&tran_psy_nb);
	return 0;
}

static void tran_battery_remove(struct platform_device *pdev)
{
	power_supply_unreg_notifier(&tran_psy_nb);
}

static const struct of_device_id tran_battery_of_match[] = {
	{ .compatible = "tran,chg_fun" },
	{ }
};
MODULE_DEVICE_TABLE(of, tran_battery_of_match);

static struct platform_driver tran_battery_driver = {
	.probe = tran_battery_probe,
	.remove = tran_battery_remove,
	.driver = { .name = "tran_battery", .of_match_table = tran_battery_of_match },
};

int ch6n_tran_battery_init(void)
{
	return platform_driver_register(&tran_battery_driver);
}

void ch6n_tran_battery_exit(void)
{
	platform_driver_unregister(&tran_battery_driver);
}

/*
 * Stock tran_get_charger_type(): true for a non-host source (type >= NONSTANDARD).
 * Reads the "charger" power supply's struct mt_charger (chg_online @376, chg_type @380).
 */
bool tran_get_charger_type(void)
{
	struct power_supply *psy = power_supply_get_by_name("charger");
	struct mt_charger *mtk_chg;
	bool res = false;

	if (!psy)
		return false;
	mtk_chg = power_supply_get_drvdata(psy);
	if (mtk_chg && mtk_chg->chg_online)
		res = mtk_chg->chg_type >= NONSTANDARD_CHARGER;
	power_supply_put(psy);
	pr_info("tran_get_charger_type res is %d\n", res);
	return res;
}
EXPORT_SYMBOL_GPL(tran_get_charger_type);

/* Transsion notify_code layout: bit7 = battery too cold, bit10 = too hot */
#define TRAN_NOTIFY_COLD	0x80
#define TRAN_NOTIFY_HOT		0x400

/* With no charger attached, mirror the battery temperature into notify_code and tell userspace. */
void tran_clear_notifycode_func(struct charger_manager *info)
{
	char *env[2] = { "CHGSTAT=1", NULL };
	int temp;

	if (get_boot_mode() == 3 || mt_get_charger_type() != CHARGER_UNKNOWN)
		return;

	temp = battery_get_bat_temperature();
	if (temp <= -18) {
		info->notify_code = (info->notify_code & ~0x10A0U) | TRAN_NOTIFY_COLD;
	} else if (temp >= 58) {
		info->notify_code = (info->notify_code & ~0xC02U) | TRAN_NOTIFY_HOT;
	} else {
		info->notify_code &= ~0x1CA2U;
		return;
	}
	kobject_uevent_env(&info->pdev->dev.kobj, KOBJ_CHANGE, env);
}
EXPORT_SYMBOL_GPL(tran_clear_notifycode_func);
