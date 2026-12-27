// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion HVDCP2.0 algorithm.  Reconstructed from the CH6n stock image
 * (mtk_hvdcp20_* @0xffffff8008ba6d34..ba7d98 and the static helpers hvdcp20_leave/set_mivr/
 * set_ta_vchr/__hvdcp20_set_ta_vchr/detect_ta).  Structure follows the PE+2.0 code but the TA
 * handshake is done with the charger IC DP/DM drivers (charger_dev_set_dp_0_6_v, set_dp_3_0_v,
 * set_dm_0_6_v, set_dp_dm_recover).
 */
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/pm_wakeup.h>
#include <upmu_common.h>
#include "mtk_charger_intf.h"
#include "mtk_charger_init.h"
#include "mtk_hvdcp20_intf.h"
#include "mtk_tc30_intf.h"

extern unsigned int mt6358_upmu_set_rg_vusb_vocal(unsigned int val);
extern unsigned int mt6358_upmu_set_rg_vusb_vosel(unsigned int val);

#define HV_VBUS_WINDOW	1000000		/* 1 V */
#define HV_VBUS_MIN_STEP	7000000	/* 7 V: adapter left 5 V */

static int hvdcp20_enable_vbus_ovp(struct charger_manager *pinfo, bool enable)
{
	int ret = pmic_enable_hw_vbus_ovp(enable);

	if (ret < 0) {
		chr_err("%s: failed, ret = %d\n", __func__, ret);
		return ret;
	}
	charger_enable_vbus_ovp(pinfo, enable);
	return ret;
}

static int hvdcp20_set_mivr(struct charger_manager *pinfo, int uV)
{
	int ret;
	bool chg2_chip_enabled = false;

	ret = charger_dev_set_mivr(pinfo->chg1_dev, uV);
	if (ret < 0)
		chr_err("%s: failed, ret = %d\n", __func__, ret);

	if (pinfo->chg2_dev) {
		charger_dev_is_chip_enabled(pinfo->chg2_dev, &chg2_chip_enabled);
		if (chg2_chip_enabled) {
			ret = charger_dev_set_mivr(pinfo->chg2_dev, uV + pinfo->data.slave_mivr_diff);
			if (ret < 0)
				chr_err("%s: chg2 failed, ret = %d\n", __func__, ret);
		}
	}
	return ret;
}

static void hvdcp20_disable_chg2(struct charger_manager *pinfo)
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

int mtk_hvdcp20_reset_ta_vchr(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret = 0, i;

	chr_debug("%s\n", __func__);
	hvdcp20_set_mivr(pinfo, pinfo->data.min_charger_voltage);

	ret = charger_dev_set_dp_dm_recover(pinfo->chg1_dev);
	if (ret < 0)
		goto err;

	/* up to three resets; stop as soon as VBUS is back at 5 V */
	for (i = 0; i < 3; i++) {
		hvdcp20_disable_chg2(pinfo);
		ret = charger_dev_reset_ta(pinfo->chg1_dev);
		if (abs(battery_get_vbus() * 1000 - hv->ta_vchr_org) < HV_VBUS_WINDOW + 1) {
			hv->is_connect = false;
			break;
		}
	}
	chr_err("%s: ret = %d\n", __func__, ret);
	return ret;
err:
	chr_err("%s: failed, ret = %d\n", __func__, ret);
	return ret;
}

static int hvdcp20_leave(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret;

	ret = mtk_hvdcp20_reset_ta_vchr(pinfo);
	if (ret < 0)
		goto out;
	if (hv->is_connect) {
		chr_err("%s: failed, is_connect = %d, ret = %d\n", __func__, hv->is_connect, ret);
		goto out;
	}
	hvdcp20_enable_vbus_ovp(pinfo, true);
out:
	hvdcp20_set_mivr(pinfo, pinfo->data.min_charger_voltage);
	return ret;
}

static int __hvdcp20_set_ta_vchr(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret;

	if (hv->is_cable_out_occur) {
		chr_err("%s: cable out occurred\n", __func__);
		return -EIO;
	}
	if (pinfo->chg2_dev) {
		bool en = false;

		charger_dev_is_chip_enabled(pinfo->chg2_dev, &en);
		if (en)
			charger_dev_enable(pinfo->chg2_dev, false);
	}
	ret = charger_dev_set_dp_0_6_v(pinfo->chg1_dev);
	if (ret < 0)
		return -EIO;
	ret = charger_dev_set_dp_3_0_v(pinfo->chg1_dev, true);
	if (ret < 0)
		return -EIO;
	ret = charger_dev_set_dm_0_6_v(pinfo->chg1_dev);
	if (ret < 0)
		return ret;
	msleep(250);
	return ret;
}

static int hvdcp20_set_ta_vchr(struct charger_manager *pinfo, u32 chr_volt)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret, retry = 0, vchr;
	bool again = false;

	for (;;) {
		ret = __hvdcp20_set_ta_vchr(pinfo);
		vchr = battery_get_vbus() * 1000;
		/*
		 * ch6n: the Tecno 18 W adapter answers the 9 V request with ~7.5 V
		 * (its own fast mode, 7.5 V / 2.4 A). Accept any clear step up from 5 V.
		 */
		if (!ret && (abs(vchr - (int)chr_volt) <= HV_VBUS_WINDOW - 1 || vchr >= HV_VBUS_MIN_STEP))
			return 0;
		hvdcp20_set_mivr(pinfo, pinfo->data.min_charger_voltage);
		chr_err("%s: retry %d, vbus %d target %u\n", __func__, retry + 1, vchr / 1000, chr_volt / 1000);
		retry++;
		/* stock: one more attempt only when the cable is still in and a charger is seen */
		if (hv->is_cable_out_occur || again || mt_get_charger_type() == CHARGER_UNKNOWN ||
		    !pinfo->enable_hv_charging)
			break;
		again = true;
	}
	chr_err("%s: failed, ta_vchr_org = %d, vbus = %d\n", __func__, hv->ta_vchr_org, vchr);
	return -EIO;
}

static int hvdcp20_detect_ta(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret;

	pmic_enable_hw_vbus_ovp(false);
	charger_enable_vbus_ovp(pinfo, false);

	ret = hvdcp20_set_ta_vchr(pinfo, hv->ta_vchr_target);
	if (ret < 0) {
		hv->to_check_chr_type = false;
		hv->is_connect = false;
		mtk_hvdcp20_reset_ta_vchr(pinfo);
		hvdcp20_enable_vbus_ovp(pinfo, true);
		chr_err("%s: failed, ret = %d\n", __func__, ret);
		return ret;
	}

	hv->is_connect = true;
	pinfo->pe.is_connect = false;	/* the other fast-charge algorithms are cleared (stock bytes @1981/1686/2649) */
	pinfo->pe2.is_connect = false;
	pinfo->tc30.is_cable_out_occur = false;
	hv->is_fast = true;
	hvdcp20_set_mivr(pinfo, hv->ta_vchr_target - 800000);
	return ret;
}

int mtk_hvdcp20_set_charging_current(struct charger_manager *pinfo, unsigned int *ichg, unsigned int *aicr)
{
	if (!pinfo->hvdcp20.is_connect)
		return -1;
	*ichg = pinfo->data.ta_ac_charger_current;
	*aicr = pinfo->data.hvdcp20_input_current;
	return 0;
}

int mtk_hvdcp20_plugout_reset(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret;
	static int check_leave_cnt;

	hv->is_connect = false;
	hv->is_fast = false;
	hv->to_check_chr_type = true;
	hv->is_cable_out_occur = false;
	check_leave_cnt = 0;
	ret = hvdcp20_enable_vbus_ovp(pinfo, true);
	hvdcp20_set_mivr(pinfo, pinfo->data.min_charger_voltage);
	return ret;
}

int mtk_hvdcp20_check_charger(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	int ret = 0;

	if (pinfo->enable_hvdcp20 != true)
		return -ENOTSUPP;
	if (!hv->is_enabled)
		return 0;

	mutex_lock(&hv->access_lock);
	__pm_stay_awake(hv->suspend_lock);

	if (hv->is_cable_out_occur)
		mtk_hvdcp20_plugout_reset(pinfo);

	if (hv->to_check_chr_type && mt_get_charger_type() == STANDARD_CHARGER &&
	    battery_get_soc() >= pinfo->data.ta_start_battery_soc &&
	    battery_get_soc() < pinfo->data.ta_stop_battery_soc) {
		hv->is_cable_out_occur = false;
		hv->is_connect = false;
		hv->is_fast = false;
		ret = mtk_hvdcp20_reset_ta_vchr(pinfo);
		if (ret >= 0) {
			ret = hvdcp20_detect_ta(pinfo);
			if (ret >= 0)
				hv->to_check_chr_type = false;
		}
	}

	__pm_relax(hv->suspend_lock);
	mutex_unlock(&hv->access_lock);
	return ret;
}

int mtk_hvdcp20_start_algotithm(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;
	static int check_leave_cnt;
	static bool vusb_toggle;
	int ret = 0, vchr, ichg;

	if (!pinfo->enable_hv_charging || !hv->is_enabled)
		return 0;

	mutex_lock(&hv->access_lock);
	__pm_stay_awake(hv->suspend_lock);

	if (!hv->is_connect) {
		ret = -EIO;
		goto out;
	}

	vchr = battery_get_vbus() * 1000;
	if (abs(vchr - hv->ta_vchr_org) < HV_VBUS_WINDOW) {	/* TA fell back to 5 V */
		check_leave_cnt++;
		if (check_leave_cnt <= 2)
			hv->to_check_chr_type = true;
		ret = hvdcp20_leave(pinfo);
		goto out;
	}

	ichg = battery_get_bat_current() * 100;
	if (ichg >= 1 && battery_get_soc() > pinfo->data.ta_stop_battery_soc &&
	    ichg < pinfo->data.hvdcp20_ichg_level_threshold) {
		ret = hvdcp20_leave(pinfo);
		if (ret < 0 || !hv->is_connect)
			goto toggle;
	}

	if (hv->is_connect) {
		vchr = battery_get_vbus() * 1000;
		if (abs(vchr - hv->ta_vchr_target) > HV_VBUS_WINDOW - 1) {
			ret = hvdcp20_set_ta_vchr(pinfo, hv->ta_vchr_target);
			if (ret < 0) {
				hvdcp20_leave(pinfo);
				goto toggle;
			}
			hvdcp20_set_mivr(pinfo, hv->ta_vchr_target - 800000);
		}
	}
toggle:
	/* stock flips the VUSB LDO trim every cycle: vocal 3/4, vosel 0/10 */
	mt6358_upmu_set_rg_vusb_vocal(vusb_toggle ? 4 : 3);
	mt6358_upmu_set_rg_vusb_vosel(vusb_toggle ? 10 : 0);
	vusb_toggle = !vusb_toggle;
out:
	__pm_relax(hv->suspend_lock);
	mutex_unlock(&hv->access_lock);
	return ret;
}

void mtk_hvdcp20_set_is_cable_out_occur(struct charger_manager *pinfo, bool out)
{
	mutex_lock(&pinfo->hvdcp20.pmic_sync_lock);
	pinfo->hvdcp20.is_cable_out_occur = out;
	mutex_unlock(&pinfo->hvdcp20.pmic_sync_lock);
}

void mtk_hvdcp20_set_to_check_chr_type(struct charger_manager *pinfo, bool check)
{
	mutex_lock(&pinfo->hvdcp20.access_lock);
	__pm_stay_awake(pinfo->hvdcp20.suspend_lock);
	pinfo->hvdcp20.to_check_chr_type = check;
	__pm_relax(pinfo->hvdcp20.suspend_lock);
	mutex_unlock(&pinfo->hvdcp20.access_lock);
}

void mtk_hvdcp20_set_is_enable(struct charger_manager *pinfo, bool enable)
{
	mutex_lock(&pinfo->hvdcp20.access_lock);
	__pm_stay_awake(pinfo->hvdcp20.suspend_lock);
	pinfo->hvdcp20.is_enabled = enable;
	__pm_relax(pinfo->hvdcp20.suspend_lock);
	mutex_unlock(&pinfo->hvdcp20.access_lock);
}

bool mtk_hvdcp20_get_to_check_chr_type(struct charger_manager *pinfo) { return pinfo->hvdcp20.to_check_chr_type; }
bool mtk_hvdcp20_get_is_connect(struct charger_manager *pinfo)
{
	return !pinfo->hvdcp20.is_cable_out_occur && pinfo->hvdcp20.is_connect;
}
bool mtk_hvdcp20_get_fast_status(struct charger_manager *pinfo) { return pinfo->hvdcp20.is_fast; }
bool mtk_hvdcp20_get_is_enable(struct charger_manager *pinfo) { return pinfo->hvdcp20.is_enabled; }

int mtk_hvdcp20_init(struct charger_manager *pinfo)
{
	struct mtk_hvdcp20 *hv = &pinfo->hvdcp20;

	hv->suspend_lock = wakeup_source_register(NULL, "hvdcp20 suspend wakelock");
	mutex_init(&hv->access_lock);
	mutex_init(&hv->pmic_sync_lock);
	hv->ta_vchr_org = 5000000;
	hv->ta_vchr_target = 9000000;
	hv->to_check_chr_type = true;
	hv->is_enabled = true;
	return 0;
}
