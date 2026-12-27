/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The 4.14 vendor drivers poke the scheduler runqueues (cpu_rq(), rq->cfs_tasks ...).
 * 6.x exports only the 'runqueues' per-cpu symbol; struct rq stays private, so take the
 * definition straight from the (same-config) kernel tree.
 */
#ifndef CH6N_SCHED_PRIV_H
#define CH6N_SCHED_PRIV_H
#include <kernel/sched/sched.h>
#endif
