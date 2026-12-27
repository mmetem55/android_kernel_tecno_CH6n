/* SPDX-License-Identifier: GPL-2.0 */
/* Transsion TC3.0 ("tc30") fast-charge algorithm, rebuilt from the CH6n stock image */
#ifndef __MTK_TC30_INTF_H__
#define __MTK_TC30_INTF_H__

struct mtk_tc30 {
	struct mutex access_lock;
	struct mutex pmic_sync_lock;
	struct wakeup_source *suspend_lock;
	int ta_vchr_org;	/* 5 V */
	int ta_vchr_target;	/* 7.5 V */
	bool to_check_chr_type;
	bool is_cable_out_occur;
	bool is_connect;
	bool is_enabled;
	bool is_fast;
	bool flag_2653;		/* stock byte @+2653, only cleared/printed */
};

int mtk_tc30_init(struct charger_manager *pinfo);
int mtk_tc30_reset_ta_vchr(struct charger_manager *pinfo);
int mtk_tc30_check_charger(struct charger_manager *pinfo);
int mtk_tc30_start_algotithm(struct charger_manager *pinfo);
int mtk_tc30_plugout_reset(struct charger_manager *pinfo);
int mtk_tc30_set_charging_current(struct charger_manager *pinfo, unsigned int *ichg, unsigned int *aicr);
void mtk_tc30_set_to_check_chr_type(struct charger_manager *pinfo, bool check);
void mtk_tc30_set_is_cable_out_occur(struct charger_manager *pinfo, bool out);
void mtk_tc30_set_is_enable(struct charger_manager *pinfo, bool enable);
bool mtk_tc30_get_to_check_chr_type(struct charger_manager *pinfo);
bool mtk_tc30_get_is_connect(struct charger_manager *pinfo);
bool mtk_tc30_get_fast_status(struct charger_manager *pinfo);
bool mtk_tc30_get_is_enable(struct charger_manager *pinfo);

#endif
