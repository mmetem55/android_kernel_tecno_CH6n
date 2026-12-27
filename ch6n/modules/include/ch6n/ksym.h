/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Core objects the GKI kernel does not export. pm_qos_compat.ko resolves them by name (kallsyms) and hands out the
 * address; the drivers read them through these macros instead of linking against the symbol.
 */
#ifndef _CH6N_KSYM_H
#define _CH6N_KSYM_H
void *ch6n_ksym(const char *name);
/* address of the core symbol, NULL when the running kernel does not have it */
#define CH6N_KSYM_ADDR(name)		((unsigned long)ch6n_ksym(name))
/* a core variable of the given type (a dummy object when the kernel does not have it) */
#define CH6N_KSYM_PTR(type, name)						\
({										\
	static type __ch6n_dummy;						\
	type *__ch6n_p = ch6n_ksym(#name);					\
	__ch6n_p ? __ch6n_p : &__ch6n_dummy;					\
})
#define CH6N_KSYM_VAL(type, name)	(*CH6N_KSYM_PTR(type, name))
/* register / unregister a probe on the core tracepoint of that name (sched_process_exit, signal_deliver, ...) */
int ch6n_tracepoint_probe_register(const char *name, void *probe, void *data);
int ch6n_tracepoint_probe_unregister(const char *name, void *probe, void *data);
#endif
