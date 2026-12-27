/* SPDX-License-Identifier: GPL-2.0 */
/*
 * MTK scheduler-extension compat: the 4.14 vendor scheduler (HMP + EAS energy tables + MTK arch_topology
 * helpers) is gone in 6.18. These shims keep the vendor bookkeeping modules (mtk_sched) running on
 * top of what the 6.18 scheduler still exposes.
 */
#ifndef CH6N_SCHED_MTK_COMPAT_H
#define CH6N_SCHED_MTK_COMPAT_H
#include <ch6n/sched_priv.h>
#include <linux/cpufreq.h>
#include <linux/arch_topology.h>
#include <linux/topology.h>

enum SCHED_LB_TYPE {
	SCHED_HMP_LB = 0,
	SCHED_EAS_LB,
	SCHED_HYBRID_LB,
	SCHED_UNKNOWN_LB
};

#define arch_is_smp() IS_ENABLED(CONFIG_SMP)

static inline unsigned long capacity_orig_of(int cpu)
{
	return arch_scale_cpu_capacity(cpu);
}

static inline unsigned long capacity_of(int cpu)
{
	return cpu_rq(cpu)->cpu_capacity;
}

static inline unsigned long capacity_curr_of(int cpu)
{
	return capacity_of(cpu);
}

/* cpu capacity scaled by the current frequency */
static inline unsigned long topology_cur_cpu_capacity(int cpu)
{
	return arch_scale_cpu_capacity(cpu) * topology_get_freq_scale(cpu) >> SCHED_CAPACITY_SHIFT;
}

/* 4.14 per-entity "load without priority" */
static inline unsigned long ch6n_loadwop(const struct sched_avg *a, unsigned long weight)
{
	return weight ? (a->load_avg * 1024UL) / weight : 0;
}

static inline int ch6n_cpufreq_get_policy(struct cpufreq_policy *policy, unsigned int cpu)
{
	struct cpufreq_policy *p = cpufreq_cpu_get(cpu);

	if (!p)
		return -EINVAL;
	*policy = *p;
	cpufreq_cpu_put(p);
	return 0;
}
#define cpufreq_get_policy ch6n_cpufreq_get_policy


/* the 4.14 scheduler features are gone: report EAS only */
#undef sched_feat
#define sched_feat(x) CH6N_SCHED_FEAT_##x
#define CH6N_SCHED_FEAT_SCHED_HMP 0
#define CH6N_SCHED_FEAT_ENERGY_AWARE 1

#define get_cpu_util(cpu) cpu_util_cfs(cpu)

/* MTK arch_topology frequency-scale helpers */
#define cpufreq_quick_get_min(cpu) ({ struct cpufreq_policy *__p = cpufreq_cpu_get(cpu); unsigned int __m = __p ? __p->min : 0; if (__p) cpufreq_cpu_put(__p); __m; })

static inline unsigned long arch_max_cpu_freq(void *x, int cpu)
{
	return cpufreq_quick_get_max(cpu);
}
#define arch_max_freq_scale(x, cpu) ((unsigned long)SCHED_CAPACITY_SCALE)
static inline unsigned long arch_min_freq_scale(void *x, int cpu)
{
	unsigned long mx = cpufreq_quick_get_max(cpu), mn = cpufreq_quick_get_min(cpu);

	return mx ? mn * SCHED_CAPACITY_SCALE / mx : 0;
}

/* HMP domains = cpu clusters */
struct hmp_domain {
	struct cpumask possible_cpus;
};
extern struct hmp_domain ch6n_hmp_domains[];
extern int ch6n_hmp_nr;
void ch6n_hmp_init(void);
#define for_each_hmp_domain_L_first(d) \
	for (ch6n_hmp_init(), (d) = &ch6n_hmp_domains[0]; (d) < &ch6n_hmp_domains[ch6n_hmp_nr]; (d)++)

extern void sched_max_util_task(int *cpu, int *pid, int *util, int *boost);

/* cpu_subsys.dev_root is gone: /sys/devices/system/cpu */
#include <linux/device.h>
#include <linux/cpu.h>
#define ch6n_cpu_root_dev (bus_get_dev_root(&cpu_subsys))

/* root_domain max/min capacity cpu bookkeeping lived in the 4.14 EAS rd */
static inline int ch6n_max_cap_cpu(void)
{
	int cpu, best = 0;

	for_each_possible_cpu(cpu)
		if (arch_scale_cpu_capacity(cpu) > arch_scale_cpu_capacity(best))
			best = cpu;
	return best;
}
static inline int ch6n_min_cap_cpu(void)
{
	int cpu, best = 0;

	for_each_possible_cpu(cpu)
		if (arch_scale_cpu_capacity(cpu) < arch_scale_cpu_capacity(best))
			best = cpu;
	return best;
}

#endif
