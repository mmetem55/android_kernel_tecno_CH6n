/* SPDX-License-Identifier: GPL-2.0 */
/* Transsion HVDCP2.0 ("hvdcp20") algorithm, rebuilt from the CH6n stock image */
#ifndef __MTK_HVDCP20_INTF_H__
#define __MTK_HVDCP20_INTF_H__

struct mtk_hvdcp20 {
	struct mutex access_lock;
	struct mutex pmic_sync_lock;
	struct wakeup_source *suspend_lock;
	int ta_vchr_org;	/* 5 V */
	int ta_vchr_target;	/* 9 V */
	bool to_check_chr_type;
	bool is_cable_out_occur;
	bool is_connect;
	bool is_enabled;
	bool is_fast;
};

int mtk_hvdcp20_init(struct charger_manager *pinfo);
int mtk_hvdcp20_reset_ta_vchr(struct charger_manager *pinfo);
int mtk_hvdcp20_check_charger(struct charger_manager *pinfo);
int mtk_hvdcp20_start_algotithm(struct charger_manager *pinfo);
int mtk_hvdcp20_plugout_reset(struct charger_manager *pinfo);
int mtk_hvdcp20_set_charging_current(struct charger_manager *pinfo, unsigned int *ichg, unsigned int *aicr);
void mtk_hvdcp20_set_to_check_chr_type(struct charger_manager *pinfo, bool check);
void mtk_hvdcp20_set_is_cable_out_occur(struct charger_manager *pinfo, bool out);
void mtk_hvdcp20_set_is_enable(struct charger_manager *pinfo, bool enable);
bool mtk_hvdcp20_get_to_check_chr_type(struct charger_manager *pinfo);
bool mtk_hvdcp20_get_is_connect(struct charger_manager *pinfo);
bool mtk_hvdcp20_get_fast_status(struct charger_manager *pinfo);
bool mtk_hvdcp20_get_is_enable(struct charger_manager *pinfo);

#endif
