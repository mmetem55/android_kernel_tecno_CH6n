// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion TC3.0 algorithm.  Reconstructed from the CH6n stock image (mtk_tc30_* @0xffffff8008ba7f10..
 * and tc30_leave/set_ta_vchr/__tc30_set_ta_vchr/detect_ta/init_ta).  The TA handshake is a GPIO pulse
 * through charger_dev_tc30_gpio_enable(); target voltage is 7.5 V.
 */
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/pm_wakeup.h>
#include <upmu_common.h>
#include "mtk_charger_intf.h"
#include "mtk_charger_init.h"

#define TC_VBUS_WINDOW	1000000

static int tc30_enable_vbus_ovp(struct charger_manager *pinfo, bool enable)
{
	int ret = pmic_enable_hw_vbus_ovp(enable);

	if (ret < 0) {
		chr_err("%s: failed, ret = %d\n", __func__, ret);
		return ret;
	}
	charger_enable_vbus_ovp(pinfo, enable);
	return ret;
}

static void tc30_disable_chg2(struct charger_manager *pinfo)
{
	bool en = false;

	if (!pinfo->chg2_dev)
		return;
	charger_dev_is_chip_enabled(pinfo->chg2_dev, &en);
	if (en) {
		charger_dev_enable(pinfo->chg2_dev, false);
		charger_dev_set_eoc_current(pinfo->chg1_dev, 200000);
	}
}

int mtk_tc30_reset_ta_vchr(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	int ret, i;

	ret = charger_dev_tc30_gpio_enable(pinfo->chg1_dev, false);
	if (ret < 0) {
		chr_err("%s: failed, ret = %d\n", __func__, ret);
		return ret;
	}
	for (i = 0; i < 3; i++) {
		tc30_disable_chg2(pinfo);
		if (abs(battery_get_vbus() * 1000 - tc->ta_vchr_org) < TC_VBUS_WINDOW + 1) {
			tc->is_connect = false;
			break;
		}
	}
	return ret;
}

static int tc30_leave(struct charger_manager *pinfo)
{
	int ret = mtk_tc30_reset_ta_vchr(pinfo);

	if (ret < 0)
		return ret;
	if (pinfo->tc30.is_connect) {
		chr_err("%s: failed, is_connect = %d, ret = %d\n", __func__, pinfo->tc30.is_connect, ret);
		return ret;
	}
	tc30_enable_vbus_ovp(pinfo, true);
	return ret;
}

static int __tc30_set_ta_vchr(struct charger_manager *pinfo)
{
	int ret;

	if (pinfo->tc30.is_cable_out_occur) {
		chr_err("%s: cable out occurred\n", __func__);
		return -EIO;
	}
	tc30_disable_chg2(pinfo);	/* stock: disable chg2 only, no eoc change */
	ret = charger_dev_tc30_gpio_enable(pinfo->chg1_dev, true);
	if (ret < 0)
		return -EIO;
	msleep(250);
	return ret;
}

static int tc30_set_ta_vchr(struct charger_manager *pinfo, u32 chr_volt)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	int ret, vchr, retry = 0;
	bool again = false;

	charger_dev_set_input_current(pinfo->chg1_dev, 1000000);
	msleep(100);
	for (;;) {
		ret = __tc30_set_ta_vchr(pinfo);
		vchr = battery_get_vbus() * 1000;
		if (!ret && abs(vchr - (int)chr_volt) <= TC_VBUS_WINDOW)
			return 0;
		retry++;
		chr_err("%s: retry %d, vbus %d target %u\n", __func__, retry, vchr / 1000, chr_volt / 1000);
		if (tc->is_cable_out_occur || again || mt_get_charger_type() == CHARGER_UNKNOWN ||
		    !pinfo->enable_hv_charging)
			break;
		again = true;
	}
	chr_err("%s: failed, ta_vchr_org = %d, vbus = %d\n", __func__, tc->ta_vchr_org, vchr);
	return -EIO;
}

static int tc30_init_ta(struct charger_manager *pinfo)
{
	pinfo->tc30.is_cable_out_occur = false;
	pinfo->tc30.is_connect = false;
	pinfo->tc30.is_fast = false;
	return 0;
}

static int tc30_detect_ta(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	int ret;

	pmic_enable_hw_vbus_ovp(false);
	charger_enable_vbus_ovp(pinfo, false);

	ret = tc30_set_ta_vchr(pinfo, tc->ta_vchr_target);
	if (ret < 0) {
		tc->to_check_chr_type = false;
		tc->is_connect = false;
		mtk_tc30_reset_ta_vchr(pinfo);
		tc30_enable_vbus_ovp(pinfo, true);
		chr_err("%s: failed, ret = %d\n", __func__, ret);
		return ret;
	}
	tc->is_connect = true;
	pinfo->pe.is_connect = false;
	pinfo->pe2.is_connect = false;
	pinfo->hvdcp20.is_cable_out_occur = false;
	tc->is_fast = true;
	return ret;
}

int mtk_tc30_set_charging_current(struct charger_manager *pinfo, unsigned int *ichg, unsigned int *aicr)
{
	if (!pinfo->tc30.is_connect)
		return -1;
	*ichg = pinfo->data.ta_ac_charger_current;
	*aicr = pinfo->data.hvdcp20_input_current;	/* stock info@1116, shared with hvdcp20 */
	return 0;
}

int mtk_tc30_plugout_reset(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	int ret;

	tc->is_connect = false;
	tc->is_fast = false;
	tc->flag_2653 = false;
	tc->to_check_chr_type = true;
	tc->is_cable_out_occur = false;
	ret = tc30_enable_vbus_ovp(pinfo, true);
	return ret;
}

int mtk_tc30_check_charger(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	int ret = 0;

	if (pinfo->enable_tc30 != true)
		return -ENOTSUPP;
	if (!tc->is_enabled)
		return 0;

	mutex_lock(&tc->access_lock);
	__pm_stay_awake(tc->suspend_lock);

	if (tc->is_cable_out_occur)
		mtk_tc30_plugout_reset(pinfo);

	if (tc->to_check_chr_type && mt_get_charger_type() == STANDARD_CHARGER &&
	    battery_get_soc() >= pinfo->data.ta_start_battery_soc &&
	    battery_get_soc() < pinfo->data.ta_stop_battery_soc) {
		tc30_init_ta(pinfo);
		ret = mtk_tc30_reset_ta_vchr(pinfo);
		if (ret >= 0) {
			ret = tc30_detect_ta(pinfo);
			if (ret >= 0)
				tc->to_check_chr_type = false;
		}
	}

	__pm_relax(tc->suspend_lock);
	mutex_unlock(&tc->access_lock);
	return ret;
}

int mtk_tc30_start_algotithm(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;
	static int check_leave_cnt;
	int ret = 0, vchr, ichg;

	if (!pinfo->enable_hv_charging || !tc->is_enabled)
		return 0;

	mutex_lock(&tc->access_lock);
	__pm_stay_awake(tc->suspend_lock);

	if (!tc->is_connect) {
		ret = -EIO;
		goto out;
	}

	vchr = battery_get_vbus() * 1000;
	if (abs(vchr - tc->ta_vchr_org) < TC_VBUS_WINDOW) {	/* TA fell back to 5 V */
		check_leave_cnt++;
		if (check_leave_cnt <= 2)
			tc->to_check_chr_type = true;
		ret = tc30_leave(pinfo);
		if (ret >= 0 && tc->is_connect)
			goto out;
	}

	ichg = battery_get_bat_current() * 100;
	if (ichg >= 1 && battery_get_soc() > pinfo->data.ta_stop_battery_soc &&
	    ichg < pinfo->data.tc30_ichg_level_threshold) {
		ret = tc30_leave(pinfo);
		if (ret < 0 || !tc->is_connect)
			goto out;
	}

	if (!tc->is_connect)
		goto out;
	vchr = battery_get_vbus() * 1000;
	if (abs(vchr - tc->ta_vchr_target) > TC_VBUS_WINDOW - 1) {
		ret = tc30_set_ta_vchr(pinfo, tc->ta_vchr_target);
		if (ret < 0)
			tc30_leave(pinfo);
	}
out:
	__pm_relax(tc->suspend_lock);
	mutex_unlock(&tc->access_lock);
	return ret;
}

void mtk_tc30_set_is_cable_out_occur(struct charger_manager *pinfo, bool out)
{
	mutex_lock(&pinfo->tc30.pmic_sync_lock);
	pinfo->tc30.is_cable_out_occur = out;
	mutex_unlock(&pinfo->tc30.pmic_sync_lock);
}

void mtk_tc30_set_to_check_chr_type(struct charger_manager *pinfo, bool check)
{
	mutex_lock(&pinfo->tc30.access_lock);
	__pm_stay_awake(pinfo->tc30.suspend_lock);
	pinfo->tc30.to_check_chr_type = check;
	__pm_relax(pinfo->tc30.suspend_lock);
	mutex_unlock(&pinfo->tc30.access_lock);
}

void mtk_tc30_set_is_enable(struct charger_manager *pinfo, bool enable)
{
	mutex_lock(&pinfo->tc30.access_lock);
	__pm_stay_awake(pinfo->tc30.suspend_lock);
	pinfo->tc30.is_enabled = enable;
	__pm_relax(pinfo->tc30.suspend_lock);
	mutex_unlock(&pinfo->tc30.access_lock);
}

bool mtk_tc30_get_to_check_chr_type(struct charger_manager *pinfo) { return pinfo->tc30.to_check_chr_type; }
bool mtk_tc30_get_is_connect(struct charger_manager *pinfo)
{
	return !pinfo->tc30.is_cable_out_occur && pinfo->tc30.is_connect;
}
bool mtk_tc30_get_fast_status(struct charger_manager *pinfo) { return pinfo->tc30.is_fast; }
bool mtk_tc30_get_is_enable(struct charger_manager *pinfo) { return pinfo->tc30.is_enabled; }

int mtk_tc30_init(struct charger_manager *pinfo)
{
	struct mtk_tc30 *tc = &pinfo->tc30;

	tc->suspend_lock = wakeup_source_register(NULL, "tc30 suspend wakelock");
	mutex_init(&tc->access_lock);
	mutex_init(&tc->pmic_sync_lock);
	tc->ta_vchr_org = 5000000;
	tc->ta_vchr_target = 7500000;
	tc->to_check_chr_type = true;
	tc->is_enabled = true;
	return 0;
}
