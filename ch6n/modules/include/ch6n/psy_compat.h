/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Vendor power_supply properties/types of the 4.14 kernel (Qualcomm/Xiaomi/MTK extensions).
 * GKI's power_supply core cannot carry them in sysfs, so they live above the upstream range:
 * they work through psy->desc->get_property()/set_property() but must NOT be listed in
 * desc->properties (use ch6n_psy_filter_props()).
 */
#ifndef __CH6N_PSY_COMPAT_H__
#define __CH6N_PSY_COMPAT_H__
#include <linux/power_supply.h>
#include <linux/slab.h>
#define CH6N_PSY_VENDOR_PROP_BASE	0x1000
#define CH6N_PSY_VENDOR_TYPE_BASE	0x100
#define POWER_SUPPLY_PROP_AUTHEN_RESULT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 0))
#define POWER_SUPPLY_PROP_AUTH_ANON	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 1))
#define POWER_SUPPLY_PROP_AUTH_BDCONST	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 2))
#define POWER_SUPPLY_PROP_BATTERY_ID_VOLTAGE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 3))
#define POWER_SUPPLY_PROP_BATTERY_TYPE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 4))
#define POWER_SUPPLY_PROP_BATTERY_VENDOR	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 5))
#define POWER_SUPPLY_PROP_BATT_ID	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 6))
#define POWER_SUPPLY_PROP_CHALLENGE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 7))
#define POWER_SUPPLY_PROP_CHARGE_COUNTER_EXT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 8))
#define POWER_SUPPLY_PROP_CHARGE_ENABLED	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 9))
#define POWER_SUPPLY_PROP_CHARGING_ENABLED	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 10))
#define POWER_SUPPLY_PROP_CHIP_OK	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 11))
#define POWER_SUPPLY_PROP_CHIP_OK_DS28E16	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 12))
#define POWER_SUPPLY_PROP_CONNECTOR_TEMP	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 13))
#define POWER_SUPPLY_PROP_DS_STATUS	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 14))
#define POWER_SUPPLY_PROP_HIZ_ENABLE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 15))
#define POWER_SUPPLY_PROP_HVDCP3_TYPE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 16))
#define POWER_SUPPLY_PROP_INPUT_CURRENT_NOW	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 17))
#define POWER_SUPPLY_PROP_INPUT_CURRENT_SETTLED	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 18))
#define POWER_SUPPLY_PROP_INPUT_SUSPEND	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 19))
#define POWER_SUPPLY_PROP_MAXIM_BATT_CYCLE_COUNT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 20))
#define POWER_SUPPLY_PROP_PAGE0_DATA	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 21))
#define POWER_SUPPLY_PROP_PAGE1_DATA	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 22))
#define POWER_SUPPLY_PROP_PAGEDATA	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 23))
#define POWER_SUPPLY_PROP_PAGENUMBER	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 24))
#define POWER_SUPPLY_PROP_QUICK_CHARGE_TYPE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 25))
#define POWER_SUPPLY_PROP_RA_DETECTED	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 26))
#define POWER_SUPPLY_PROP_REAL_TYPE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 27))
#define POWER_SUPPLY_PROP_RESISTANCE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 28))
#define POWER_SUPPLY_PROP_RESISTANCE_ID	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 29))
#define POWER_SUPPLY_PROP_REVERSE_CHG_CC	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 30))
#define POWER_SUPPLY_PROP_REVERSE_CHG_OTG	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 31))
#define POWER_SUPPLY_PROP_REVERSE_CHG_STATUS	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 32))
#define POWER_SUPPLY_PROP_REVERSE_LIMIT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 33))
#define POWER_SUPPLY_PROP_ROMID	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 34))
#define POWER_SUPPLY_PROP_SC_ALARM_STATUS	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 35))
#define POWER_SUPPLY_PROP_SC_BATTERY_CURRENT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 36))
#define POWER_SUPPLY_PROP_SC_BATTERY_PRESENT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 37))
#define POWER_SUPPLY_PROP_SC_BATTERY_TEMPERATURE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 38))
#define POWER_SUPPLY_PROP_SC_BATTERY_VOLTAGE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 39))
#define POWER_SUPPLY_PROP_SC_BUS_CURRENT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 40))
#define POWER_SUPPLY_PROP_SC_BUS_TEMPERATURE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 41))
#define POWER_SUPPLY_PROP_SC_BUS_VOLTAGE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 42))
#define POWER_SUPPLY_PROP_SC_DIE_TEMPERATURE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 43))
#define POWER_SUPPLY_PROP_SC_FAULT_STATUS	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 44))
#define POWER_SUPPLY_PROP_SC_VBUS_ERROR_STATUS	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 45))
#define POWER_SUPPLY_PROP_SC_VBUS_PRESENT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 46))
#define POWER_SUPPLY_PROP_SESSION_SEED	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 47))
#define POWER_SUPPLY_PROP_SHUTDOWN_DELAY	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 48))
#define POWER_SUPPLY_PROP_S_SECRET	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 49))
#define POWER_SUPPLY_PROP_TEMP_CONNECT	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 50))
#define POWER_SUPPLY_PROP_TX_ADAPTER	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 51))
#define POWER_SUPPLY_PROP_TYPEC_CC_ORIENTATION	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 52))
#define POWER_SUPPLY_PROP_TYPEC_MODE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 53))
#define POWER_SUPPLY_PROP_USB_HC	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 54))
#define POWER_SUPPLY_PROP_USB_OTG	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 55))
#define POWER_SUPPLY_PROP_VBUS_DISABLE	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 56))
#define POWER_SUPPLY_PROP_VERIFY_MODEL_NAME	((enum power_supply_property)(CH6N_PSY_VENDOR_PROP_BASE + 57))
#define POWER_SUPPLY_TYPE_BATT_VERIFY	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 0))
#define POWER_SUPPLY_TYPE_BMS	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 1))
#define POWER_SUPPLY_TYPE_PARALLEL	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 2))
#define POWER_SUPPLY_TYPE_USB_FLOAT	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 3))
#define POWER_SUPPLY_TYPE_USB_HVDCP	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 4))
#define POWER_SUPPLY_TYPE_USB_HVDCP_3	((enum power_supply_type)(CH6N_PSY_VENDOR_TYPE_BASE + 5))

/* copy of a property array without the vendor-only ids (caller kfree()s the result) */
static inline enum power_supply_property *
ch6n_psy_filter_props(const enum power_supply_property *in, size_t n, size_t *out_n)
{
	enum power_supply_property *o = kmalloc_array(n, sizeof(*o), GFP_KERNEL);
	size_t i, k = 0;

	if (!o)
		return NULL;
	for (i = 0; i < n; i++)
		if ((int)in[i] < CH6N_PSY_VENDOR_PROP_BASE)
			o[k++] = in[i];
	*out_n = k;
	return o;
}

/*
 * power_supply_register() builds sysfs attributes from desc->properties[]; vendor-only property ids are outside
 * power_supply_attrs[], so register a private copy of the descriptor without them. get/set_property keep
 * receiving every id (power_supply_get_property() does not range-check), which is how the MTK battery/charger
 * drivers talk to each other.
 */
static inline struct power_supply *
ch6n_psy_register(struct device *parent, const struct power_supply_desc *desc, const struct power_supply_config *cfg)
{
	struct power_supply_desc *d = devm_kmemdup(parent, desc, sizeof(*desc), GFP_KERNEL);
	enum power_supply_property *props;
	size_t n = 0;

	if (!d)
		return ERR_PTR(-ENOMEM);
	props = ch6n_psy_filter_props(desc->properties, desc->num_properties, &n);
	if (!props)
		return ERR_PTR(-ENOMEM);
	d->properties = props;	/* leaked with the psy: lives as long as the supply */
	d->num_properties = n;
	return (power_supply_register)(parent, d, cfg);
}
static inline struct power_supply *
ch6n_devm_psy_register(struct device *parent, const struct power_supply_desc *desc, const struct power_supply_config *cfg)
{
	struct power_supply_desc *d = devm_kmemdup(parent, desc, sizeof(*desc), GFP_KERNEL);
	enum power_supply_property *props;
	size_t n = 0;

	if (!d)
		return ERR_PTR(-ENOMEM);
	props = ch6n_psy_filter_props(desc->properties, desc->num_properties, &n);
	if (!props)
		return ERR_PTR(-ENOMEM);
	d->properties = props;
	d->num_properties = n;
	return (devm_power_supply_register)(parent, d, cfg);
}
#define power_supply_register(p, d, c)		ch6n_psy_register(p, d, c)
#define devm_power_supply_register(p, d, c)	ch6n_devm_psy_register(p, d, c)
#endif
