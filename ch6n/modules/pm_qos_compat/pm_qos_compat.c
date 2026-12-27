// SPDX-License-Identifier: GPL-2.0
/*
 * pm_qos_compat: MediaTek 4.14 pm_qos classes (DDR/VCORE OPP, MM frequency, bandwidth ...)
 * re-implemented as a small standalone provider. Table recovered from kernel/power/qos.c of the
 * stock CH6n kernel (class order, aggregation type, default value).
 */
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/plist.h>
#include <linux/notifier.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <ch6n/pm_qos_compat.h>

enum qtype { QT_MAX, QT_MIN, QT_SUM };

struct qclass {
	enum qtype type;
	s32 def;
};

static const struct qclass classes[PM_QOS_NUM_CLASSES] = {
	[PM_QOS_RESERVED] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_CPU_DMA_LATENCY] = { .type = QT_MIN, .def = (2000*USEC_PER_SEC) },
	[PM_QOS_NETWORK_LATENCY] = { .type = QT_MIN, .def = (2000*USEC_PER_SEC) },
	[PM_QOS_NETWORK_THROUGHPUT] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_CPU_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_GPU_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_MM_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_MD_PERI_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_OTHER_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_MM0_BANDWIDTH_LIMITER] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_MM1_BANDWIDTH_LIMITER] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_DDR_OPP] = { .type = QT_MIN, .def = 16 },
	[PM_QOS_EMI_OPP] = { .type = QT_MIN, .def = 16 },
	[PM_QOS_VCORE_OPP] = { .type = QT_MIN, .def = 16 },
	[PM_QOS_VCORE_DVFS_FIXED_OPP] = { .type = QT_MIN, .def = 16 },
	[PM_QOS_SCP_VCORE_REQUEST] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_POWER_MODEL_DDR_REQUEST] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_POWER_MODEL_VCORE_REQUEST] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_VCORE_DVFS_FORCE_OPP] = { .type = QT_MIN, .def = 32 },
	[PM_QOS_DISP_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_MDP_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_VDEC_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_VENC_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_IMG_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_CAM_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_DPE_FREQ] = { .type = QT_MAX, .def = 0 },
	[PM_QOS_ISP_HRT_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_APU_MEMORY_BANDWIDTH] = { .type = QT_SUM, .def = 0 },
	[PM_QOS_VVPU_OPP] = { .type = QT_MIN, .def = 3 },
};

struct qstate {
	struct plist_head list;
	s32 target;
	struct blocking_notifier_head nh;
};

static struct qstate st[PM_QOS_NUM_CLASSES];
static DEFINE_MUTEX(qlock);

static s32 calc(int c)
{
	struct qstate *s = &st[c];
	struct plist_node *n;
	s32 v;

	if (plist_head_empty(&s->list))
		return classes[c].def;
	switch (classes[c].type) {
	case QT_MIN:
		return plist_first(&s->list)->prio;
	case QT_MAX:
		return plist_last(&s->list)->prio;
	default:
		v = 0;
		plist_for_each(n, &s->list)
			v += n->prio;
		return v;
	}
}

/* called with qlock held; returns true when the notifiers must run */
static bool recalc(int c, s32 *nv)
{
	s32 old = st[c].target;

	*nv = calc(c);
	st[c].target = *nv;
	return *nv != old;
}

/* outside qlock, as in 4.19: a notifier may update another request */
static void notify(int c, bool changed, s32 nv)
{
	if (changed)
		blocking_notifier_call_chain(&st[c].nh, nv, NULL);
}

static void set_value(struct ch6n_pm_qos_request *req, s32 value)
{
	int c = req->pm_qos_class;
	bool changed = false;
	s32 nv = 0;

	if (value == PM_QOS_DEFAULT_VALUE)
		value = classes[c].def;
	mutex_lock(&qlock);
	if (req->node.prio != value) {
		plist_del(&req->node, &st[c].list);
		plist_node_init(&req->node, value);
		plist_add(&req->node, &st[c].list);
		changed = recalc(c, &nv);
	}
	mutex_unlock(&qlock);
	notify(c, changed, nv);
}

/* must not go through pm_qos_update_request(): it would cancel_delayed_work_sync() itself */
static void upd_timeout(struct work_struct *w)
{
	struct ch6n_pm_qos_request *r = container_of(to_delayed_work(w), struct ch6n_pm_qos_request, work);

	set_value(r, PM_QOS_DEFAULT_VALUE);
}

void pm_qos_add_request(struct ch6n_pm_qos_request *req, int c, s32 value)
{
	bool changed;
	s32 nv;

	if (!req || c <= 0 || c >= PM_QOS_NUM_CLASSES)
		return;
	if (value == PM_QOS_DEFAULT_VALUE)
		value = classes[c].def;
	req->pm_qos_class = c;
	INIT_DELAYED_WORK(&req->work, upd_timeout);
	mutex_lock(&qlock);
	plist_node_init(&req->node, value);
	plist_add(&req->node, &st[c].list);
	changed = recalc(c, &nv);
	mutex_unlock(&qlock);
	notify(c, changed, nv);
}
EXPORT_SYMBOL_GPL(pm_qos_add_request);

void pm_qos_update_request(struct ch6n_pm_qos_request *req, s32 value)
{
	if (!req || !req->pm_qos_class)
		return;
	cancel_delayed_work_sync(&req->work);
	set_value(req, value);
}
EXPORT_SYMBOL_GPL(pm_qos_update_request);

void pm_qos_update_request_timeout(struct ch6n_pm_qos_request *req, s32 value, unsigned long us)
{
	if (!req || !req->pm_qos_class)
		return;
	pm_qos_update_request(req, value);
	schedule_delayed_work(&req->work, usecs_to_jiffies(us));
}
EXPORT_SYMBOL_GPL(pm_qos_update_request_timeout);

void pm_qos_remove_request(struct ch6n_pm_qos_request *req)
{
	bool changed;
	s32 nv;
	int c;

	if (!req || !req->pm_qos_class)
		return;
	c = req->pm_qos_class;
	cancel_delayed_work_sync(&req->work);
	mutex_lock(&qlock);
	plist_del(&req->node, &st[c].list);
	changed = recalc(c, &nv);
	mutex_unlock(&qlock);
	notify(c, changed, nv);
	req->pm_qos_class = 0;
}
EXPORT_SYMBOL_GPL(pm_qos_remove_request);

int pm_qos_request_active(struct ch6n_pm_qos_request *req)
{
	return req && req->pm_qos_class != 0;
}
EXPORT_SYMBOL_GPL(pm_qos_request_active);

/* consumers see pm_qos_request() renamed by the compat macro (the struct tag shares that name) */
int ch6n_pm_qos_request(int c)
{
	return (c > 0 && c < PM_QOS_NUM_CLASSES) ? st[c].target : 0;
}
EXPORT_SYMBOL_GPL(ch6n_pm_qos_request);

int pm_qos_add_notifier(int c, struct notifier_block *nb)
{
	return (c > 0 && c < PM_QOS_NUM_CLASSES) ? blocking_notifier_chain_register(&st[c].nh, nb) : -EINVAL;
}
EXPORT_SYMBOL_GPL(pm_qos_add_notifier);

int pm_qos_remove_notifier(int c, struct notifier_block *nb)
{
	return (c > 0 && c < PM_QOS_NUM_CLASSES) ? blocking_notifier_chain_unregister(&st[c].nh, nb) : -EINVAL;
}
EXPORT_SYMBOL_GPL(pm_qos_remove_notifier);

unsigned long ch6n_kallsyms_lookup_name(const char *name);

/*
 * Bring-up: SELinux permissive, so that adb shell works in the stock (user build)
 * recovery. init switches back to enforcing when it loads the policy, therefore
 * the flag is cleared again and again for a while. enforcing is the first member
 * of struct selinux_state (CONFIG_SECURITY_SELINUX_DEVELOP).
 */
static bool ch6n_permissive = true;
module_param(ch6n_permissive, bool, 0444);
static bool *ch6n_enforcing;
static int ch6n_permissive_rounds = 600;

static void ch6n_permissive_fn(struct work_struct *w)
{
	if (READ_ONCE(*ch6n_enforcing)) {
		WRITE_ONCE(*ch6n_enforcing, false);
		pr_notice("ch6n: SELinux set to permissive\n");
	}
	if (--ch6n_permissive_rounds > 0)
		schedule_delayed_work(to_delayed_work(w), HZ);
}
static DECLARE_DELAYED_WORK(ch6n_permissive_work, ch6n_permissive_fn);

static int __init pm_qos_compat_init(void)
{
	int i;

	for (i = 0; i < PM_QOS_NUM_CLASSES; i++) {
		plist_head_init(&st[i].list);
		BLOCKING_INIT_NOTIFIER_HEAD(&st[i].nh);
		st[i].target = classes[i].def;
	}
	/* resolve now: the first lookup registers a kprobe and sleeps, and later callers may hold a spinlock */
	ch6n_kallsyms_lookup_name("kallsyms_lookup_name");
	if (ch6n_permissive) {
		ch6n_enforcing = (bool *)ch6n_kallsyms_lookup_name("selinux_state");
		if (ch6n_enforcing)
			schedule_delayed_work(&ch6n_permissive_work, HZ);
	}
	return 0;
}
module_init(pm_qos_compat_init);
MODULE_DESCRIPTION("MediaTek 4.14 pm_qos compatibility provider");
MODULE_LICENSE("GPL");
