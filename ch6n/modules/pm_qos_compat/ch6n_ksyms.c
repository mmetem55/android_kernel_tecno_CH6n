// SPDX-License-Identifier: GPL-2.0
/*
 * Core functions the 4.14 MediaTek drivers call that the GKI kernel does not export.
 *
 * The GKI core stays untouched. Each function is resolved by name once (ch6n_kallsyms_lookup_name(), see
 * ch6n_fb.c) and re-exported under its own name, so the drivers link against this module instead of vmlinux.
 * The pointer types spell out the prototype of the core function exactly: with kCFI the type hash of an indirect
 * call has to match the callee.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/cpumask.h>
#include <linux/device.h>
#include <asm/ptrace.h>
#include <linux/printk.h>

struct cpuidle_state;
struct pm_qos_constraints;
struct mm_struct;
struct files_struct;
struct cma;
struct tick_device;
struct tick_sched;
struct mmc_host;
struct mmc_card;

unsigned long ch6n_kallsyms_lookup_name(const char *name);

#define CH6N_RESOLVE(fn, name)							\
({										\
	if (!(fn)) {								\
		(fn) = (void *)ch6n_kallsyms_lookup_name(name);			\
		if (!(fn))							\
			pr_warn_once("pm_qos_compat: %s not found\n", name);	\
	}									\
	(fn);									\
})

unsigned int nr_iowait_cpu(int cpu)
{
	static unsigned int (*fn)(int);

	if (!CH6N_RESOLVE(fn, "nr_iowait_cpu"))
		return 0;
	return fn(cpu);
}
EXPORT_SYMBOL_GPL(nr_iowait_cpu);

int idle_cpu(int cpu)
{
	static int (*fn)(int);

	if (!CH6N_RESOLVE(fn, "idle_cpu"))
		return 0;
	return fn(cpu);
}
EXPORT_SYMBOL_GPL(idle_cpu);

unsigned long cpu_util_cfs(int cpu)
{
	static unsigned long (*fn)(int);

	if (!CH6N_RESOLVE(fn, "cpu_util_cfs"))
		return 0;
	return fn(cpu);
}
EXPORT_SYMBOL_GPL(cpu_util_cfs);

long sched_setaffinity(pid_t pid, const struct cpumask *new_mask)
{
	static long (*fn)(pid_t, const struct cpumask *);

	if (!CH6N_RESOLVE(fn, "sched_setaffinity"))
		return -ENOSYS;
	return fn(pid, new_mask);
}
EXPORT_SYMBOL_GPL(sched_setaffinity);

void sched_idle_set_state(struct cpuidle_state *idle_state)
{
	static void (*fn)(struct cpuidle_state *);

	if (CH6N_RESOLVE(fn, "sched_idle_set_state"))
		fn(idle_state);
}
EXPORT_SYMBOL_GPL(sched_idle_set_state);

void machine_power_off(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "machine_power_off"))
		fn();
}
EXPORT_SYMBOL_GPL(machine_power_off);

void put_task_stack(struct task_struct *tsk)
{
	static void (*fn)(struct task_struct *);

	if (CH6N_RESOLVE(fn, "put_task_stack"))
		fn(tsk);
}
EXPORT_SYMBOL_GPL(put_task_stack);

void set_dumpable(struct mm_struct *mm, int value)
{
	static void (*fn)(struct mm_struct *, int);

	if (CH6N_RESOLVE(fn, "set_dumpable"))
		fn(mm, value);
}
EXPORT_SYMBOL_GPL(set_dumpable);

void put_files_struct(struct files_struct *files)
{
	static void (*fn)(struct files_struct *);

	if (CH6N_RESOLVE(fn, "put_files_struct"))
		fn(files);
}
EXPORT_SYMBOL_GPL(put_files_struct);

phys_addr_t cma_get_base(const struct cma *cma)
{
	static phys_addr_t (*fn)(const struct cma *);

	if (!CH6N_RESOLVE(fn, "cma_get_base"))
		return 0;
	return fn(cma);
}
EXPORT_SYMBOL_GPL(cma_get_base);

phys_addr_t memblock_start_of_DRAM(void)
{
	static phys_addr_t (*fn)(void);

	if (!CH6N_RESOLVE(fn, "memblock_start_of_DRAM"))
		return 0;
	return fn();
}
EXPORT_SYMBOL_GPL(memblock_start_of_DRAM);

int device_online(struct device *dev)
{
	static int (*fn)(struct device *);

	if (!CH6N_RESOLVE(fn, "device_online"))
		return -ENOSYS;
	return fn(dev);
}
EXPORT_SYMBOL_GPL(device_online);

int device_offline(struct device *dev)
{
	static int (*fn)(struct device *);

	if (!CH6N_RESOLVE(fn, "device_offline"))
		return -ENOSYS;
	return fn(dev);
}
EXPORT_SYMBOL_GPL(device_offline);

void disable_cpuidle(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "disable_cpuidle"))
		fn();
}
EXPORT_SYMBOL_GPL(disable_cpuidle);

void irq_enter(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "irq_enter"))
		fn();
}
EXPORT_SYMBOL_GPL(irq_enter);

void irq_exit(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "irq_exit"))
		fn();
}
EXPORT_SYMBOL_GPL(irq_exit);

void ct_irq_enter_irqson(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "ct_irq_enter_irqson"))
		fn();
}
EXPORT_SYMBOL_GPL(ct_irq_enter_irqson);

void ct_irq_exit_irqson(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "ct_irq_exit_irqson"))
		fn();
}
EXPORT_SYMBOL_GPL(ct_irq_exit_irqson);

const char * kallsyms_lookup(unsigned long addr, unsigned long *symbolsize, unsigned long *offset, char **modname, char *namebuf)
{
	static const char * (*fn)(unsigned long, unsigned long *, unsigned long *, char **, char *);

	if (!CH6N_RESOLVE(fn, "kallsyms_lookup"))
		return NULL;
	return fn(addr, symbolsize, offset, modname, namebuf);
}
EXPORT_SYMBOL_GPL(kallsyms_lookup);

int lookup_symbol_name(unsigned long addr, char *symname)
{
	static int (*fn)(unsigned long, char *);

	if (!CH6N_RESOLVE(fn, "lookup_symbol_name"))
		return -ERANGE;
	return fn(addr, symname);
}
EXPORT_SYMBOL_GPL(lookup_symbol_name);

void log_irq_wakeup_reason(int irq)
{
	static void (*fn)(int);

	if (CH6N_RESOLVE(fn, "log_irq_wakeup_reason"))
		fn(irq);
}
EXPORT_SYMBOL_GPL(log_irq_wakeup_reason);

void arch_send_call_function_single_ipi(int cpu)
{
	static void (*fn)(int);

	if (CH6N_RESOLVE(fn, "arch_send_call_function_single_ipi"))
		fn(cpu);
}
EXPORT_SYMBOL_GPL(arch_send_call_function_single_ipi);

void bust_spinlocks(int yes)
{
	static void (*fn)(int);

	if (CH6N_RESOLVE(fn, "bust_spinlocks"))
		fn(yes);
}
EXPORT_SYMBOL_GPL(bust_spinlocks);

void print_modules(void)
{
	static void (*fn)(void);

	if (CH6N_RESOLVE(fn, "print_modules"))
		fn();
}
EXPORT_SYMBOL_GPL(print_modules);

void __show_regs(struct pt_regs *regs)
{
	static void (*fn)(struct pt_regs *);

	if (CH6N_RESOLVE(fn, "__show_regs"))
		fn(regs);
}
EXPORT_SYMBOL_GPL(__show_regs);

struct tick_device * tick_get_device(int cpu)
{
	static struct tick_device * (*fn)(int);

	if (!CH6N_RESOLVE(fn, "tick_get_device"))
		return NULL;
	return fn(cpu);
}
EXPORT_SYMBOL_GPL(tick_get_device);

struct tick_sched * tick_get_tick_sched(int cpu)
{
	static struct tick_sched * (*fn)(int);

	if (!CH6N_RESOLVE(fn, "tick_get_tick_sched"))
		return NULL;
	return fn(cpu);
}
EXPORT_SYMBOL_GPL(tick_get_tick_sched);

bool tick_nohz_idle_got_tick(void)
{
	static bool (*fn)(void);

	if (!CH6N_RESOLVE(fn, "tick_nohz_idle_got_tick"))
		return false;
	return fn();
}
EXPORT_SYMBOL_GPL(tick_nohz_idle_got_tick);

bool tick_nohz_tick_stopped(void)
{
	static bool (*fn)(void);

	if (!CH6N_RESOLVE(fn, "tick_nohz_tick_stopped"))
		return false;
	return fn();
}
EXPORT_SYMBOL_GPL(tick_nohz_tick_stopped);

void mmc_detach_bus(struct mmc_host *host)
{
	static void (*fn)(struct mmc_host *);

	if (CH6N_RESOLVE(fn, "mmc_detach_bus"))
		fn(host);
}
EXPORT_SYMBOL_GPL(mmc_detach_bus);

void mmc_power_off(struct mmc_host *host)
{
	static void (*fn)(struct mmc_host *);

	if (CH6N_RESOLVE(fn, "mmc_power_off"))
		fn(host);
}
EXPORT_SYMBOL_GPL(mmc_power_off);

void mmc_remove_card(struct mmc_card *card)
{
	static void (*fn)(struct mmc_card *);

	if (CH6N_RESOLVE(fn, "mmc_remove_card"))
		fn(card);
}
EXPORT_SYMBOL_GPL(mmc_remove_card);

void mmc_retune_disable(struct mmc_host *host)
{
	static void (*fn)(struct mmc_host *);

	if (CH6N_RESOLVE(fn, "mmc_retune_disable"))
		fn(host);
}
EXPORT_SYMBOL_GPL(mmc_retune_disable);

int mmc_io_rw_direct(struct mmc_card *card, int write, unsigned fn, unsigned addr, u8 in, u8 *out)
{
	static int (*fp)(struct mmc_card *, int, unsigned, unsigned, u8, u8 *);

	if (!CH6N_RESOLVE(fp, "mmc_io_rw_direct"))
		return -ENOSYS;
	return fp(card, write, fn, addr, in, out);
}
EXPORT_SYMBOL_GPL(mmc_io_rw_direct);


/* data the drivers read: their addresses, resolved once */
void *ch6n_ksym(const char *name)
{
	return (void *)ch6n_kallsyms_lookup_name(name);
}
EXPORT_SYMBOL_GPL(ch6n_ksym);

/* core tracepoints are not exported (__tracepoint_<name>): find them by name and register through the exported API */
#include <linux/tracepoint.h>
struct ch6n_tp_find {
	const char *name;
	struct tracepoint *tp;
};
static void ch6n_tp_cb(struct tracepoint *tp, void *priv)
{
	struct ch6n_tp_find *f = priv;

	if (!strcmp(tp->name, f->name))
		f->tp = tp;
}
int ch6n_tracepoint_probe_register(const char *name, void *probe, void *data)
{
	struct ch6n_tp_find f = { .name = name };

	for_each_kernel_tracepoint(ch6n_tp_cb, &f);
	return f.tp ? tracepoint_probe_register(f.tp, probe, data) : -ENOENT;
}
EXPORT_SYMBOL_GPL(ch6n_tracepoint_probe_register);
int ch6n_tracepoint_probe_unregister(const char *name, void *probe, void *data)
{
	struct ch6n_tp_find f = { .name = name };

	for_each_kernel_tracepoint(ch6n_tp_cb, &f);
	return f.tp ? tracepoint_probe_unregister(f.tp, probe, data) : -ENOENT;
}
EXPORT_SYMBOL_GPL(ch6n_tracepoint_probe_unregister);

s32 pm_qos_read_value(struct pm_qos_constraints *c)
{
	static s32 (*fp)(struct pm_qos_constraints *);

	if (!CH6N_RESOLVE(fp, "pm_qos_read_value"))
		return 0;
	return fp(c);
}
EXPORT_SYMBOL_GPL(pm_qos_read_value);

struct sighand_struct *__lock_task_sighand(struct task_struct *tsk, unsigned long *flags)
{
	static struct sighand_struct *(*fp)(struct task_struct *, unsigned long *);

	if (!CH6N_RESOLVE(fp, "__lock_task_sighand"))
		return NULL;
	return fp(tsk, flags);
}
EXPORT_SYMBOL_GPL(__lock_task_sighand);
