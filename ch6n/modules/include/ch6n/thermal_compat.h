/* SPDX-License-Identifier: GPL-2.0 */
/*
 * 4.14 thermal-zone API on top of the 6.18 thermal core.
 *
 *  - struct ch6n_tz_ops : the old struct thermal_zone_device_ops (bind/unbind/get_trip_xx, notify ...)
 *  - ch6n_tz_register() : old thermal_zone_device_register(type, ntrips, mask, devdata, ops, tzp, passive, polling)
 *      builds the trip table through ops->get_trip_type, get_trip_temp, get_trip_hyst and registers with
 *      thermal_zone_device_register_with_trips() using wrapper ops.
 *  - thermal_zone_bind_cooling_device()/_unbind: the core no longer exports them; bindings are decided in
 *      should_bind().  The vendor ->bind() callback is run in "capture mode": the bind calls it makes are
 *      recorded and turned into the cooling_spec the core asks for.
 *  - tz->devdata/tz->type/... are private to the core: use thermal_zone_device_priv()/_type().
 */
#ifndef __CH6N_THERMAL_COMPAT_H__
#define __CH6N_THERMAL_COMPAT_H__
#include <linux/thermal.h>
#include <ch6n/compat-4x.h>
#include <linux/slab.h>
#include <linux/xarray.h>
#include <linux/mutex.h>
#include <linux/sched.h>


#define CH6N_TZ_MAX_BIND	64

struct ch6n_tz_bind_ent {
	struct thermal_zone_device *tz;
	struct thermal_cooling_device *cdev;
	int trip;
	unsigned long upper, lower;
	unsigned int weight;
};

struct ch6n_tz_ent {
	const struct ch6n_tz_ops *lops;
	int ntrips;
	struct thermal_zone_device_ops nops;
	/* the 6.x core hides tz->polling_delay: poll through our own delayed work so drivers can retune it */
	struct thermal_zone_device *tz;
	struct delayed_work dw;
	int poll_ms;
	int last_temp;
};

static DEFINE_XARRAY(ch6n_tz_xa);
static DEFINE_MUTEX(ch6n_tz_reg_lock);
/* the core calls should_bind() from inside zone registration, which holds ch6n_tz_reg_lock */
static DEFINE_MUTEX(ch6n_tz_bind_lock);
static struct ch6n_tz_ent *ch6n_tz_pending;
static struct thermal_zone_device *ch6n_tz_capture_tz;
static struct ch6n_tz_bind_ent ch6n_tz_cap[CH6N_TZ_MAX_BIND];
static int ch6n_tz_ncap;

static void ch6n_tz_poll_fn(struct work_struct *w)
{
	struct ch6n_tz_ent *e = container_of(to_delayed_work(w), struct ch6n_tz_ent, dw);

	thermal_zone_device_update(e->tz, THERMAL_EVENT_UNSPECIFIED);
	if (e->poll_ms > 0)
		schedule_delayed_work(&e->dw, msecs_to_jiffies(e->poll_ms));
}

static inline struct ch6n_tz_ent *ch6n_tz_ent_of(struct thermal_zone_device *tz)
{
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	return e ?: ch6n_tz_pending;
}

static void *ch6n_tz_pending_devdata;
static inline void *ch6n_tz_priv_np(struct thermal_zone_device *tz)
{
	return tz ? thermal_zone_device_priv(tz) : ch6n_tz_pending_devdata;
}

#define CH6N_TRIP_IDX(trip)	((int)(long)(trip)->priv)

static inline int ch6n_tzw_get_temp(struct thermal_zone_device *tz, int *t)
{
	struct ch6n_tz_ent *e = ch6n_tz_ent_of(tz);
	int ret = e->lops->get_temp(tz, t);

	if (!ret)
		e->last_temp = *t; /* what tz->temperature used to hold */
	return ret;
}

static inline int ch6n_tzw_set_trips(struct thermal_zone_device *tz, int low, int high)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->set_trips ? o->set_trips(tz, low, high) : 0;
}

static inline int ch6n_tzw_change_mode(struct thermal_zone_device *tz, enum thermal_device_mode m)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->set_mode ? o->set_mode(tz, m) : 0;
}

static inline int ch6n_tzw_set_trip_temp(struct thermal_zone_device *tz, const struct thermal_trip *trip, int temp)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->set_trip_temp ? o->set_trip_temp(tz, CH6N_TRIP_IDX(trip), temp) : 0;
}

static inline int ch6n_tzw_get_crit_temp(struct thermal_zone_device *tz, int *t)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->get_crit_temp ? o->get_crit_temp(tz, t) : -EINVAL;
}

static inline int ch6n_tzw_set_emul_temp(struct thermal_zone_device *tz, int t)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->set_emul_temp ? o->set_emul_temp(tz, t) : -EINVAL;
}

static inline int ch6n_tzw_get_trend(struct thermal_zone_device *tz, const struct thermal_trip *trip,
				     enum thermal_trend *trend)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;

	return o->get_trend ? o->get_trend(tz, CH6N_TRIP_IDX(trip), trend) : -EINVAL;
}

static inline void ch6n_tz_notify_type(struct thermal_zone_device *tz, enum thermal_trip_type type)
{
	struct ch6n_tz_ent *e = ch6n_tz_ent_of(tz);
	int i;

	if (!e->lops->notify)
		return;
	for (i = 0; i < e->ntrips; i++) {
		enum thermal_trip_type tt;

		if (e->lops->get_trip_type && !e->lops->get_trip_type(tz, i, &tt) && tt == type) {
			e->lops->notify(tz, i, type);
			return;
		}
	}
}
static inline void ch6n_tzw_hot(struct thermal_zone_device *tz) { ch6n_tz_notify_type(tz, THERMAL_TRIP_HOT); }
static inline void ch6n_tzw_critical(struct thermal_zone_device *tz)
{
	ch6n_tz_notify_type(tz, THERMAL_TRIP_CRITICAL);
	thermal_zone_device_critical(tz);
}

/* the vendor bind() decides which (trip, cdev) pairs bind by calling thermal_zone_bind_cooling_device() */
static inline int thermal_zone_bind_cooling_device(struct thermal_zone_device *tz, int trip,
						   struct thermal_cooling_device *cdev,
						   unsigned long upper, unsigned long lower,
						   unsigned int weight)
{
	if (ch6n_tz_capture_tz != tz || ch6n_tz_ncap >= CH6N_TZ_MAX_BIND)
		return -EOPNOTSUPP;
	ch6n_tz_cap[ch6n_tz_ncap++] = (struct ch6n_tz_bind_ent){ tz, cdev, trip, upper, lower, weight };
	return 0;
}

static inline bool ch6n_tzw_should_bind(struct thermal_zone_device *tz, const struct thermal_trip *trip,
					struct thermal_cooling_device *cdev, struct cooling_spec *c)
{
	const struct ch6n_tz_ops *o = ch6n_tz_ent_of(tz)->lops;
	bool ret = false;
	int i, idx = CH6N_TRIP_IDX(trip);

	if (!o->bind)
		return false;
	mutex_lock(&ch6n_tz_bind_lock);
	ch6n_tz_capture_tz = tz;
	ch6n_tz_ncap = 0;
	o->bind(tz, cdev);
	for (i = 0; i < ch6n_tz_ncap; i++) {
		if (ch6n_tz_cap[i].cdev == cdev && ch6n_tz_cap[i].trip == idx) {
			c->upper = ch6n_tz_cap[i].upper;
			c->lower = ch6n_tz_cap[i].lower;
			c->weight = ch6n_tz_cap[i].weight ?: 1;
			ret = true;
			break;
		}
	}
	ch6n_tz_capture_tz = NULL;
	mutex_unlock(&ch6n_tz_bind_lock);
	return ret;
}

static inline struct thermal_zone_device *
ch6n_tz_register(const char *type, int ntrips, int mask, void *devdata, const struct ch6n_tz_ops *lops,
		 struct thermal_zone_params *tzp, int passive_delay, int polling_delay)
{
	struct ch6n_tz_ent *e = kzalloc(sizeof(*e), GFP_KERNEL);
	struct thermal_trip *trips = NULL;
	struct thermal_zone_device *tz;
	int i;

	if (!e)
		return ERR_PTR(-ENOMEM);
	if (ntrips) {
		trips = kcalloc(ntrips, sizeof(*trips), GFP_KERNEL);
		if (!trips) {
			kfree(e);
			return ERR_PTR(-ENOMEM);
		}
	}
	e->lops = lops;
	e->ntrips = ntrips;
	e->poll_ms = polling_delay;
	INIT_DELAYED_WORK(&e->dw, ch6n_tz_poll_fn);
	e->nops.should_bind = ch6n_tzw_should_bind;
	e->nops.get_temp = ch6n_tzw_get_temp;
	e->nops.set_trips = ch6n_tzw_set_trips;
	e->nops.change_mode = ch6n_tzw_change_mode;
	e->nops.set_trip_temp = ch6n_tzw_set_trip_temp;
	e->nops.get_crit_temp = ch6n_tzw_get_crit_temp;
	e->nops.set_emul_temp = ch6n_tzw_set_emul_temp;
	e->nops.get_trend = ch6n_tzw_get_trend;
	e->nops.hot = ch6n_tzw_hot;
	e->nops.critical = ch6n_tzw_critical;

	mutex_lock(&ch6n_tz_reg_lock);
	ch6n_tz_pending = e;
	ch6n_tz_pending_devdata = devdata;

	/* the trip callbacks need a tz that does not exist yet: pass NULL, ch6n_tz_priv_np() returns devdata */
	for (i = 0; i < ntrips; i++) {
		int temp = 0, hyst = 0;
		enum thermal_trip_type tt = THERMAL_TRIP_ACTIVE;

		if (lops->get_trip_type)
			lops->get_trip_type(NULL, i, &tt);
		if (lops->get_trip_temp && lops->get_trip_temp(NULL, i, &temp))
			temp = 0;
		if (lops->get_trip_hyst)
			lops->get_trip_hyst(NULL, i, &hyst);
		trips[i].type = tt;
		/* an unknown trip temperature must never fire (a bound sysrst cooler powers off) */
		trips[i].temperature = temp > 0 ? temp : THERMAL_TEMP_INVALID;
		trips[i].hysteresis = hyst;
		trips[i].priv = (void *)(long)i;
		trips[i].flags = lops->set_trip_temp ? THERMAL_TRIP_FLAG_RW_TEMP : 0;
	}

	tz = thermal_zone_device_register_with_trips(type, trips, ntrips, devdata, &e->nops, tzp, 0, 0);
	if (!IS_ERR(tz)) {
		e->tz = tz;
		xa_store(&ch6n_tz_xa, (unsigned long)tz, e, GFP_KERNEL);
		if (e->poll_ms > 0)
			schedule_delayed_work(&e->dw, msecs_to_jiffies(e->poll_ms));
	}
	ch6n_tz_pending = NULL;
	mutex_unlock(&ch6n_tz_reg_lock);
	/* 4.x zones start enabled; 6.x ignores every update until this */
	if (!IS_ERR(tz) && thermal_zone_device_enable(tz))
		pr_warn("ch6n: cannot enable thermal zone %s\n", type);
	kfree(trips);
	if (IS_ERR(tz))
		kfree(e);
	return tz;
}

static inline void ch6n_tz_unregister(struct thermal_zone_device *tz)
{
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	if (e)
		cancel_delayed_work_sync(&e->dw);
	/* the core still calls the ops while unregistering (hwmon removal reads the critical temp) */
	thermal_zone_device_unregister(tz);
	xa_erase(&ch6n_tz_xa, (unsigned long)tz);
	kfree(e);
}

/* thermal->polling_delay = X;  (vendor drivers retune the polling period from get_temp) */
void ch6n_tz_set_polling(struct thermal_zone_device *tz, int ms)
{
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	if (!e)
		return;
	e->poll_ms = ms;
	if (ms > 0)
		mod_delayed_work(system_wq, &e->dw, msecs_to_jiffies(ms));
}

void ch6n_tz_poll_cancel(struct thermal_zone_device *tz)
{
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	if (e)
		cancel_delayed_work(&e->dw);
}

void ch6n_tz_poll_mod(struct thermal_zone_device *tz, unsigned long delay_jiffies)
{
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	if (e)
		mod_delayed_work(system_freezable_power_efficient_wq, &e->dw, delay_jiffies);
}

int *ch6n_tz_temp_ptr(struct thermal_zone_device *tz)
{
	static int zero;
	struct ch6n_tz_ent *e = xa_load(&ch6n_tz_xa, (unsigned long)tz);

	return e ? &e->last_temp : &zero;
}
#endif
