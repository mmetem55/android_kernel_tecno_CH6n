#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
/*
 * Helpers the 4.14 MTK scheduler (HMP/EAS/schedtune, in kernel/sched/) exported to mtk_sched and
 * its users. 6.18 has none of that, so they are rebuilt on top of what is available: cpu capacity,
 * CFS utilisation and the cluster topology. No schedtune boost groups exist (always 0).
 */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/pid.h>
#include <linux/sched.h>
#include <uapi/linux/sched/types.h>
#include <ch6n/sched_mtk_compat.h>

/* EAS efficiency "turning point" bookkeeping (only reported through eas_plus sysfs) */
int cpu_eff_tp = 1024;
unsigned long long big_cpu_eff_tp = 1024;
EXPORT_SYMBOL(cpu_eff_tp);
EXPORT_SYMBOL(big_cpu_eff_tp);

/*
 * schedtune groups (0 root, 1 foreground, 2 background, 3 top-app) only record the requested values:
 * 6.18 has no schedtune, and the cpu cgroup path that would carry uclamp is userspace policy.
 */
#define CH6N_NGROUP 5
static int ch6n_grp_boost[CH6N_NGROUP];
static int ch6n_grp_prefer_idle[CH6N_NGROUP];

int group_boost_read(int group_idx)
{
	return (group_idx >= 0 && group_idx < CH6N_NGROUP) ? ch6n_grp_boost[group_idx] : 0;
}
EXPORT_SYMBOL(group_boost_read);

int group_prefer_idle_read(int group_idx)
{
	return (group_idx >= 0 && group_idx < CH6N_NGROUP) ? ch6n_grp_prefer_idle[group_idx] : 0;
}
EXPORT_SYMBOL(group_prefer_idle_read);

int boost_write_for_perf_idx(int idx, int boost_value)
{
	if (idx < 0 || idx >= CH6N_NGROUP)
		return -ERANGE;
	ch6n_grp_boost[idx] = clamp(boost_value, 0, 100);
	return 0;
}
EXPORT_SYMBOL(boost_write_for_perf_idx);

int prefer_idle_for_perf_idx(int idx, int prefer_idle)
{
	if (idx < 0 || idx >= CH6N_NGROUP)
		return -ERANGE;
	ch6n_grp_prefer_idle[idx] = prefer_idle;
	return 0;
}
EXPORT_SYMBOL(prefer_idle_for_perf_idx);

/* 4.14 core.c: EAS capacity margin (default 1280 = 25% headroom) */
static unsigned int ch6n_capacity_margin = 1280;

void set_capacity_margin(unsigned int margin)
{
	ch6n_capacity_margin = margin;
}
EXPORT_SYMBOL(set_capacity_margin);

unsigned int get_capacity_margin(void)
{
	return ch6n_capacity_margin;
}
EXPORT_SYMBOL(get_capacity_margin);

/* 4.14 core.c: uclamp.min of one task in percent -> real uclamp via sched_setattr */
int set_task_util_min_pct(pid_t pid, unsigned int pct)
{
	struct sched_attr attr = {
		.sched_flags = SCHED_FLAG_KEEP_ALL | SCHED_FLAG_UTIL_CLAMP_MIN,
		.sched_util_min = pct * SCHED_CAPACITY_SCALE / 100,
	};
	struct task_struct *p;
	int ret;

	if (pid <= 0)
		return -EINVAL;
	if (pct > 100)
		return -ERANGE;
	p = get_pid_task(find_vpid(pid), PIDTYPE_PID);
	if (!p)
		return -ESRCH;
	attr.sched_policy = p->policy;
	attr.sched_nice = task_nice(p);
	ret = sched_setattr_nocheck(p, &attr);
	put_task_struct(p);
	return ret;
}
EXPORT_SYMBOL(set_task_util_min_pct);

/* 4.14 schedutil up/down limits: 6.18 schedutil has one rate_limit_us, written through sysfs */
static int ch6n_sugov_rate(int cpu, unsigned int us)
{
	struct file *f;
	char path[96], val[16];
	loff_t pos = 0;
	ssize_t n;

	snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/schedutil/rate_limit_us", cpu);
	f = filp_open(path, O_WRONLY, 0);
	if (IS_ERR(f))
		return PTR_ERR(f);
	n = kernel_write(f, val, scnprintf(val, sizeof(val), "%u", us), &pos);
	filp_close(f, NULL);
	return n < 0 ? n : 0;
}

int schedutil_set_up_rate_limit_us(int cpu, unsigned int rate_limit_us)
{
	return ch6n_sugov_rate(cpu, rate_limit_us);
}
EXPORT_SYMBOL(schedutil_set_up_rate_limit_us);

int schedutil_set_down_rate_limit_us(int cpu, unsigned int rate_limit_us)
{
	return 0;	/* shortcut: no separate down limit in 6.18 schedutil */
}
EXPORT_SYMBOL(schedutil_set_down_rate_limit_us);

/* cpufreq_schedutil.c hook: nothing in 6.18 calls it, consumers register in vain */
void (*cpufreq_notifier_fp)(int cluster_id, unsigned long freq);
EXPORT_SYMBOL(cpufreq_notifier_fp);

/* eas_plus.c: task-rotation switch (the rotation worker itself is not ported) */
unsigned int sysctl_sched_rotation_enable;
void set_sched_rotation_enable(bool enable)
{
	sysctl_sched_rotation_enable = enable;
}
EXPORT_SYMBOL(set_sched_rotation_enable);

/* eas_plus.c: turning-point capacity needs the EAS energy model of 4.14: keep the default */
void set_sched_turn_point_cap(void)
{
}
EXPORT_SYMBOL(set_sched_turn_point_cap);

/* sched_ctl user-space cpuset limits per cgroup id: recorded only (cpuset is enforced by cgroups) */
static struct cpumask ch6n_global_cpus[8];
static bool ch6n_global_cpus_set[8];

void set_user_space_global_cpuset(struct cpumask *global_cpus, int cgroup_id)
{
	if (cgroup_id < 0 || cgroup_id >= 8)
		return;
	cpumask_copy(&ch6n_global_cpus[cgroup_id], global_cpus);
	ch6n_global_cpus_set[cgroup_id] = true;
}
EXPORT_SYMBOL(set_user_space_global_cpuset);

void unset_user_space_global_cpuset(int cgroup_id)
{
	if (cgroup_id >= 0 && cgroup_id < 8)
		ch6n_global_cpus_set[cgroup_id] = false;
}
EXPORT_SYMBOL(unset_user_space_global_cpuset);

int schedtune_task_boost(struct task_struct *tsk)
{
	return 0;
}
EXPORT_SYMBOL(schedtune_task_boost);

unsigned long boosted_cpu_util(int cpu, unsigned long other_util)
{
	return cpu_util_cfs(cpu) + other_util;
}
EXPORT_SYMBOL(boosted_cpu_util);

void get_task_util(struct task_struct *p, unsigned long *util, unsigned long *boosted_util)
{
	*util = READ_ONCE(p->se.avg.util_avg);
	*boosted_util = *util;
}
EXPORT_SYMBOL(get_task_util);

static unsigned long max_cpu_cap(void)
{
	unsigned long m = 0;
	int cpu;

	for_each_possible_cpu(cpu)
		m = max(m, arch_scale_cpu_capacity(cpu));
	return m;
}

static unsigned long min_cpu_cap(void)
{
	unsigned long m = ULONG_MAX;
	int cpu;

	for_each_possible_cpu(cpu)
		m = min(m, arch_scale_cpu_capacity(cpu));
	return m;
}

unsigned int hmp_cpu_is_fastest(int cpu)
{
	return arch_scale_cpu_capacity(cpu) == max_cpu_cap();
}
EXPORT_SYMBOL(hmp_cpu_is_fastest);

unsigned int hmp_cpu_is_slowest(int cpu)
{
	return arch_scale_cpu_capacity(cpu) == min_cpu_cap();
}
EXPORT_SYMBOL(hmp_cpu_is_slowest);

bool is_intra_domain(int prev, int target)
{
	return arch_scale_cpu_capacity(prev) == arch_scale_cpu_capacity(target);
}
EXPORT_SYMBOL(is_intra_domain);

unsigned long capacity_spare_without(int cpu, struct task_struct *p)
{
	unsigned long cap = capacity_of(cpu);
	unsigned long util = cpu_util_cfs(cpu);

	if (task_cpu(p) == cpu)	/* the task's own contribution is already part of the cpu util */
		util -= min(util, (unsigned long)READ_ONCE(p->se.avg.util_avg));
	return cap > util ? cap - util : 0;
}
EXPORT_SYMBOL(capacity_spare_without);

/* eas_plus sync-wakeup hint switch: no consumer in 6.18 scheduler, value only recorded */
unsigned int sysctl_sched_sync_hint_enable = 1;
EXPORT_SYMBOL(sysctl_sched_sync_hint_enable);

/* schedtune-era "uclamp min of cgroup idx" in percent: recorded only (cgroup uclamp is userspace policy) */
static int ch6n_grp_uclamp_min[CH6N_NGROUP];

int uclamp_min_pct_for_perf_idx(int group_idx, int min_value)
{
	if (group_idx < 0 || group_idx >= CH6N_NGROUP)
		return -ERANGE;
	ch6n_grp_uclamp_min[group_idx] = clamp(min_value, 0, 100);
	return 0;
}
EXPORT_SYMBOL(uclamp_min_pct_for_perf_idx);
