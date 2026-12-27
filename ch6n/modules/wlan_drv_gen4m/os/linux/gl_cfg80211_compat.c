// SPDX-License-Identifier: GPL-2.0
/*
 * cfg80211 callback adapters: the 4.14 driver implements cfg80211_ops with the 4.14 prototypes,
 * android17-6.18 changed them (wdev instead of ndev for key/station ops, link_id and radio_idx
 * arguments, update_mgmt_frame_registrations).  Each *_cb below has the 6.18 prototype and calls
 * the unchanged stock handler.
 */
#include "precomp.h"
#include "gl_cfg80211.h"

#define NDEV(w) ((w)->netdev)

int mtk_cfg_add_key_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id, u8 key_index,
		       bool pairwise, const u8 *mac_addr, struct key_params *params)
{
	return mtk_cfg_add_key(wiphy, NDEV(wdev), key_index, pairwise, mac_addr, params);
}

int mtk_cfg_get_key_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id, u8 key_index,
		       bool pairwise, const u8 *mac_addr, void *cookie,
		       void (*callback)(void *cookie, struct key_params *))
{
	return mtk_cfg_get_key(wiphy, NDEV(wdev), key_index, pairwise, mac_addr, cookie, callback);
}

int mtk_cfg_del_key_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id, u8 key_index,
		       bool pairwise, const u8 *mac_addr)
{
	return mtk_cfg_del_key(wiphy, NDEV(wdev), key_index, pairwise, mac_addr);
}

int mtk_cfg_set_default_key_cb(struct wiphy *wiphy, struct net_device *ndev, int link_id,
			       u8 key_index, bool unicast, bool multicast)
{
	return mtk_cfg_set_default_key(wiphy, ndev, key_index, unicast, multicast);
}

int mtk_cfg_set_default_mgmt_key_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int link_id,
				    u8 key_index)
{
	return mtk_cfg_set_default_mgmt_key(wiphy, NDEV(wdev), key_index);
}

int mtk_cfg_get_station_cb(struct wiphy *wiphy, struct wireless_dev *wdev, const u8 *mac,
			   struct station_info *sinfo)
{
	return mtk_cfg_get_station(wiphy, NDEV(wdev), mac, sinfo);
}

#if CFG_SUPPORT_TDLS
int mtk_cfg_change_station_cb(struct wiphy *wiphy, struct wireless_dev *wdev, const u8 *mac,
			      struct station_parameters *params)
{
	return mtk_cfg_change_station(wiphy, NDEV(wdev), mac, params);
}

int mtk_cfg_add_station_cb(struct wiphy *wiphy, struct wireless_dev *wdev, const u8 *mac,
			   struct station_parameters *params)
{
	return mtk_cfg_add_station(wiphy, NDEV(wdev), mac, params);
}

int mtk_cfg_tdls_mgmt_cb(struct wiphy *wiphy, struct net_device *dev, const u8 *peer,
			 int link_id, u8 action_code, u8 dialog_token, u16 status_code,
			 u32 peer_capability, bool initiator, const u8 *buf, size_t len)
{
	return mtk_cfg_tdls_mgmt(wiphy, dev, peer, action_code, dialog_token, status_code,
				 peer_capability, initiator, buf, len);
}
#endif

int mtk_cfg_del_station_cb(struct wiphy *wiphy, struct wireless_dev *wdev,
			   struct station_del_parameters *params)
{
	return mtk_cfg_del_station(wiphy, NDEV(wdev), params);
}

#if (CFG_SUPPORT_DFS_MASTER == 1)
int mtk_cfg_start_radar_detection_cb(struct wiphy *wiphy, struct net_device *dev,
				     struct cfg80211_chan_def *chandef, u32 cac_time_ms,
				     int link_id)
{
	return mtk_cfg_start_radar_detection(wiphy, dev, chandef, cac_time_ms);
}
#endif

int mtk_cfg_remain_on_channel_cb(struct wiphy *wiphy, struct wireless_dev *wdev,
				 struct ieee80211_channel *chan, unsigned int duration, u64 *cookie,
				 const u8 *rx_addr)
{
	return mtk_cfg_remain_on_channel(wiphy, wdev, chan, duration, cookie);
}

/* 6.x replaced mgmt_frame_register(frame_type, reg) by a registration bitmap */
#define TRAN_MGMT_REG_CACHE 8
static struct { struct wireless_dev *wdev; u32 mask; } mgmt_reg_cache[TRAN_MGMT_REG_CACHE];
static DEFINE_SPINLOCK(mgmt_reg_lock);

void mtk_cfg_update_mgmt_frame_registrations_cb(struct wiphy *wiphy, struct wireless_dev *wdev,
						struct mgmt_frame_regs *upd)
{
	u32 old = 0, now = upd->interface_stypes, diff;
	int i, slot = -1;
	unsigned long flags;

	spin_lock_irqsave(&mgmt_reg_lock, flags);
	for (i = 0; i < TRAN_MGMT_REG_CACHE; i++) {
		if (mgmt_reg_cache[i].wdev == wdev) {
			slot = i;
			old = mgmt_reg_cache[i].mask;
			break;
		}
		if (slot < 0 && !mgmt_reg_cache[i].wdev)
			slot = i;
	}
	if (slot >= 0) {
		mgmt_reg_cache[slot].wdev = wdev;
		mgmt_reg_cache[slot].mask = now;
	}
	spin_unlock_irqrestore(&mgmt_reg_lock, flags);

	diff = old ^ now;
	for (i = 0; i < 16; i++)
		if (diff & BIT(i))
			mtk_cfg_mgmt_frame_register(wiphy, wdev, (IEEE80211_FTYPE_MGMT | (i << 4)),
						    !!(now & BIT(i)));
}

#if (CFG_ENABLE_WIFI_DIRECT_CFG_80211 != 0)
int mtk_cfg_change_beacon_cb(struct wiphy *wiphy, struct net_device *dev,
			     struct cfg80211_ap_update *info)
{
	return mtk_cfg_change_beacon(wiphy, dev, &info->beacon);
}

int mtk_cfg_stop_ap_cb(struct wiphy *wiphy, struct net_device *dev, unsigned int link_id)
{
	return mtk_cfg_stop_ap(wiphy, dev);
}

int mtk_cfg_set_wiphy_params_cb(struct wiphy *wiphy, int radio_idx, u32 changed)
{
	return mtk_cfg_set_wiphy_params(wiphy, changed);
}

int mtk_cfg_set_bitrate_mask_cb(struct wiphy *wiphy, struct net_device *dev,
				unsigned int link_id, const u8 *peer,
				const struct cfg80211_bitrate_mask *mask)
{
	return mtk_cfg_set_bitrate_mask(wiphy, dev, peer, mask);
}

int mtk_cfg_set_txpower_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int radio_idx,
			   enum nl80211_tx_power_setting type, int mbm)
{
	return mtk_cfg_set_txpower(wiphy, wdev, type, mbm);
}

int mtk_cfg_get_txpower_cb(struct wiphy *wiphy, struct wireless_dev *wdev, int radio_idx,
			   unsigned int link_id, int *dbm)
{
	return mtk_cfg_get_txpower(wiphy, wdev, dbm);
}
#endif
