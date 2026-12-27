#include "ch6n_member_defs.h" /* ch6n member defs */
// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion perf monitor (stock tran_monitor_init / tran_perf_monitor_work_func).
 * Every 10 s: per-process CPU time delta, the five busiest processes and the busiest CPU
 * share are logged.  Debug logging only; no user visible interface.
 */
#include <linux/module.h>
#include <linux/workqueue.h>
#include <linux/sched/signal.h>
#include <linux/sched/cputime.h>
#include <linux/cpumask.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/kernel_stat.h>
#include <linux/tick.h>

#define TRAN_PERF_MON_MS	10000
#define TRAN_MON_PIDS		(8 * 1024)	/* stock tracks pid < 8192 */

struct tran_perf_mon {
	struct delayed_work work;
	u64 *old;	/* cputime at previous sample, by pid */
	u64 *delta;
	char (*name)[TASK_COMM_LEN];
};

static struct workqueue_struct *tran_perf_wq;
static struct tran_perf_mon *tran_mon;

static void tran_perf_monitor_work_func(struct work_struct *work)
{
	struct tran_perf_mon *m = container_of(to_delayed_work(work), struct tran_perf_mon, work);
	u64 thr = (u64)TRAN_PERF_MON_MS * num_online_cpus() * 1000;
	int top[5] = { -1, -1, -1, -1, -1 };
	struct task_struct *p;
	int i, j;

	queue_delayed_work(tran_perf_wq, &m->work, msecs_to_jiffies(TRAN_PERF_MON_MS));
	memset(m->delta, 0, TRAN_MON_PIDS * sizeof(u64));

	rcu_read_lock();
	for_each_process(p) {
		u64 ut, st, now;
		int pid = p->pid;

		if (pid >= TRAN_MON_PIDS)
			continue;
		thread_group_cputime_adjusted(p, &ut, &st);
		now = ut + st;
		if (now >= m->old[pid])
			m->delta[pid] = now - m->old[pid];
		m->old[pid] = now;
		strscpy(m->name[pid], p->comm, TASK_COMM_LEN);
	}
	rcu_read_unlock();

	/* five busiest, each delta must stay below the all-cpu budget */
	for (i = 0; i < 5; i++) {
		u64 best = 0;

		for (j = 0; j < TRAN_MON_PIDS; j++) {
			int k;
			bool used = false;

			for (k = 0; k < i; k++)
				used |= top[k] == j;
			if (!used && m->delta[j] > best && m->delta[j] < thr) {
				best = m->delta[j];
				top[i] = j;
			}
		}
	}
	pr_info("[K] cpu monitor: period %d(ms) cpus %u\n", TRAN_PERF_MON_MS, num_online_cpus());
	for (i = 0; i < 5; i++)
		if (top[i] >= 0)
			pr_info("[K] pid: %d %20s usage: %llu(ms)\n", top[i], m->name[top[i]],
				div_u64(m->delta[top[i]], NSEC_PER_MSEC));
}

int tran_monitor_init(void)
{
	struct tran_perf_mon *m;

	if (!tran_perf_wq)
		tran_perf_wq = alloc_workqueue("tran_perf_monitor_wq", WQ_UNBOUND, 1);
	if (!tran_perf_wq)
		return -ENOMEM;
	m = vzalloc(sizeof(*m));
	if (!m)
		goto fail;
	m->old = vzalloc(TRAN_MON_PIDS * sizeof(u64));
	m->delta = vzalloc(TRAN_MON_PIDS * sizeof(u64));
	m->name = vzalloc(TRAN_MON_PIDS * TASK_COMM_LEN);
	if (!m->old || !m->delta || !m->name)
		goto fail_m;
	INIT_DELAYED_WORK(&m->work, tran_perf_monitor_work_func);
	tran_mon = m;
	queue_delayed_work(tran_perf_wq, &m->work, msecs_to_jiffies(TRAN_PERF_MON_MS));
	return 0;
fail_m:
	vfree(m->old);
	vfree(m->delta);
	vfree(m->name);
	vfree(m);
fail:
	destroy_workqueue(tran_perf_wq);
	tran_perf_wq = NULL;
	return -ENOMEM;
}

void tran_monitor_exit(void)
{
	if (!tran_mon)
		return;
	cancel_delayed_work_sync(&tran_mon->work);
	destroy_workqueue(tran_perf_wq);
	vfree(tran_mon->old);
	vfree(tran_mon->delta);
	vfree(tran_mon->name);
	vfree(tran_mon);
	tran_mon = NULL;
	tran_perf_wq = NULL;
}
