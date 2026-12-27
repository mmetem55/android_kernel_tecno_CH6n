/* SPDX-License-Identifier: GPL-2.0 */
/* Old 4.14 definitions needed by ported vendor code (force-included). */
#ifndef __CH6N_COMPAT_4X_H__
#define __CH6N_COMPAT_4X_H__
#ifndef CLK_IS_BASIC
#define CLK_IS_BASIC 0
#endif

#include <linux/time64.h>
#include <linux/timekeeping.h>
#include <linux/ktime.h>
/* 4.14 struct timespec / timespec helpers -> 64-bit versions */
#define timespec		timespec64
#define timespec_sub		timespec64_sub
#define timespec_add		timespec64_add
#define timespec_to_ns		timespec64_to_ns
#define ns_to_timespec		ns_to_timespec64
#define timespec_compare	timespec64_compare
#define getnstimeofday(ts)	ktime_get_real_ts64(ts)
#define getnstimeofday64(ts)	ktime_get_real_ts64(ts)
#define get_monotonic_boottime(ts) ktime_get_boottime_ts64(ts)
#define getboottime(ts)		getboottime64(ts)
#define ktime_get_ts(ts)	ktime_get_ts64(ts)
#define current_kernel_time()	ktime_to_timespec64(ktime_get_coarse_real())
static inline struct timespec64 get_monotonic_coarse(void)
{
	struct timespec64 ts;

	ktime_get_coarse_ts64(&ts);
	return ts;
}
static inline void get_monotonic_coarse64(struct timespec64 *ts) { ktime_get_coarse_ts64(ts); }
/* struct timeval / do_gettimeofday */
#define timeval __kernel_old_timeval
static inline void do_gettimeofday(struct __kernel_old_timeval *tv)
{
	struct timespec64 ts;

	ktime_get_real_ts64(&ts);
	tv->tv_sec = ts.tv_sec;
	tv->tv_usec = ts.tv_nsec / 1000;
}
#define timeval_to_ns(tv)	((s64)(tv)->tv_sec * NSEC_PER_SEC + (tv)->tv_usec * NSEC_PER_USEC)
/* MTK additions to arch/arm64 uapi/asm/setup.h (dram layout from bootloader) */
#include <linux/types.h>
#ifndef CH6N_DRAM_INFO_DEFINED
#define CH6N_DRAM_INFO_DEFINED
struct mem_desc {
	u64 start;
	u64 size;
};
struct dram_info {
	u32 rank_num;
	struct mem_desc rank_info[4];
};
#endif
#include <linux/device/driver.h>
#ifndef DRIVER_ATTR
#define DRIVER_ATTR(_name, _mode, _show, _store) \
	struct driver_attribute driver_attr_##_name = __ATTR(_name, _mode, _show, _store)
#endif
#include <asm/sysreg.h>
#ifndef arch_counter_get_cntvct
static inline u64 arch_counter_get_cntvct(void)
{
	return read_sysreg(cntvct_el0);
}
static inline u64 arch_counter_get_cntfrq(void)
{
	return read_sysreg(cntfrq_el0);
}
#endif
#include <linux/cpumask.h>
#include <linux/topology.h>
#include <linux/sched/clock.h>
#define ktime_get_boot_ns()	ktime_get_boottime_ns()
#define ktime_get_boot_fast_ns()	ktime_get_boottime_ns()
#define ktime_get_mono_fast_ns()	ktime_get_mono_fast_ns()
/* MediaTek sched_clock extension: ns timestamp + the arch timer cycle it corresponds to */
static inline unsigned long long sched_clock_get_cyc(unsigned long long *cyc_ret)
{
	unsigned long long cyc = read_sysreg(cntvct_el0);

	if (cyc_ret)
		*cyc_ret = cyc;
	return sched_clock();
}
/* MediaTek cluster topology helpers (arch/arm64/kernel/topology.c) */
static inline int arch_get_nr_clusters(void)
{
	int cpu, n = 0;
	unsigned long seen = 0;

	for_each_possible_cpu(cpu) {
		int id = topology_cluster_id(cpu);

		if (id < 0 || id >= BITS_PER_LONG)
			id = topology_physical_package_id(cpu);
		if (!(seen & (1UL << (id & (BITS_PER_LONG - 1))))) {
			seen |= 1UL << (id & (BITS_PER_LONG - 1));
			n++;
		}
	}
	return n ? n : 1;
}
static inline int arch_get_cluster_id(unsigned int cpu)
{
	int id = topology_cluster_id(cpu);

	return id < 0 ? topology_physical_package_id(cpu) : id;
}
static inline void arch_get_cluster_cpus(struct cpumask *cpus, int cluster_id)
{
	int cpu;

	cpumask_clear(cpus);
	for_each_possible_cpu(cpu)
		if (arch_get_cluster_id(cpu) == cluster_id)
			cpumask_set_cpu(cpu, cpus);
}
static inline int arch_is_multi_cluster(void)
{
	return arch_get_nr_clusters() > 1;
}
#ifndef __asmeq
#define __asmeq(x, y)	""
#endif
#include <ch6n/psy_compat.h>
#include <linux/dma-mapping.h>
#include <linux/platform_device.h>
#include <linux/vmalloc.h>
#define dma_zalloc_coherent(d, s, h, f)	dma_alloc_coherent(d, s, h, (f) | __GFP_ZERO)
#define ktime_to_timespec(kt)		ktime_to_timespec64(kt)
/*
 * arm64 __dma_flush_area()/__dma_map_area()/__dma_unmap_area() are not exported to GKI modules:
 * go through the DMA API on a private device (arch_sync_dma_* does the same cache maintenance).
 */
static inline struct device *ch6n_dma_sync_dev(void)
{
	static struct platform_device *pd;

	/* one device per translation unit: a fixed id fails with -EEXIST for all but the first */
	if (!pd)
		pd = platform_device_register_simple("ch6n_dma_sync",
						     PLATFORM_DEVID_AUTO, NULL, 0);
	return IS_ERR_OR_NULL(pd) ? NULL : &pd->dev;
}
static inline void ch6n_dma_sync_phys(phys_addr_t pa, size_t n, bool for_cpu)
{
	struct device *d = ch6n_dma_sync_dev();

	if (!d)
		return;
	if (for_cpu)
		dma_sync_single_for_cpu(d, pa, n, DMA_BIDIRECTIONAL);
	else
		dma_sync_single_for_device(d, pa, n, DMA_BIDIRECTIONAL);
}
/* vmap()ed buffers (ion_map_kernel) have no linear address: go page by page */
static inline void ch6n_dma_sync_virt(const void *p, size_t n, bool for_cpu)
{
	if (!is_vmalloc_addr(p)) {
		ch6n_dma_sync_phys(virt_to_phys(p), n, for_cpu);
		return;
	}
	while (n) {
		size_t off = offset_in_page(p);
		size_t len = min_t(size_t, n, PAGE_SIZE - off);
		unsigned long pfn = vmalloc_to_pfn(p);

		if (pfn_valid(pfn))
			ch6n_dma_sync_phys(PFN_PHYS(pfn) + off, len, for_cpu);
		p += len;
		n -= len;
	}
}
/*
 * dma-direct syncs a scatterlist through sg_dma_address(). ION tables carry the
 * M4U MVA there, so that would maintain unrelated RAM. Sync the pages instead,
 * which is what the 4.14 IOMMU dma_ops did.
 */
#include <linux/scatterlist.h>
static inline void ch6n_dma_sync_sg(struct scatterlist *sgl, int nents, bool for_cpu)
{
	struct scatterlist *sg;
	int i;

	for_each_sg(sgl, sg, nents, i) {
		if (!sg_page(sg) || !pfn_valid(page_to_pfn(sg_page(sg))))
			continue;
		ch6n_dma_sync_phys(sg_phys(sg), sg->length, for_cpu);
	}
}
#define dma_sync_sg_for_device(dev, sg, n, dir)	((void)(dev), (void)(dir), ch6n_dma_sync_sg(sg, n, false))
#define dma_sync_sg_for_cpu(dev, sg, n, dir)	((void)(dev), (void)(dir), ch6n_dma_sync_sg(sg, n, true))
static inline void __dma_map_area(const void *p, size_t n, int dir)
{
	ch6n_dma_sync_virt(p, n, false);
}
static inline void __dma_unmap_area(const void *p, size_t n, int dir)
{
	ch6n_dma_sync_virt(p, n, true);
}
static inline void __dma_flush_area(const void *p, size_t n)
{
	__dma_map_area(p, n, DMA_BIDIRECTIONAL);
	__dma_unmap_area(p, n, DMA_BIDIRECTIONAL);
}
#define __dma_inv_area(p, n)		__dma_unmap_area(p, n, DMA_FROM_DEVICE)
#define __dma_clean_area(p, n)		__dma_map_area(p, n, DMA_TO_DEVICE)
#include <linux/io.h>
#define ioremap_nocache(a, s)		ioremap(a, s)
#define ioremap_nocache_wc(a, s)	ioremap_wc(a, s)
#include <linux/compat.h>
#ifndef CH6N_COMPAT_TIMEVAL
#define CH6N_COMPAT_TIMEVAL
struct compat_timeval {
	s32		tv_sec;
	s32		tv_usec;
};
#endif
#define __inval_dcache_area(p, n)	__dma_unmap_area((const void *)(p), n, DMA_FROM_DEVICE)
#define __flush_dcache_area(p, n)	__dma_flush_area((const void *)(p), n)
#define __clean_dcache_area_poc(p, n)	__dma_map_area((const void *)(p), n, DMA_TO_DEVICE)
#define flush_cache_all()		do { } while (0)
#include <linux/mm.h>
#include <linux/mmap_lock.h>
/* follow_pfn() was removed: same semantics on top of follow_pfnmap_*() (caller holds mmap lock) */
static inline int follow_pfn(struct vm_area_struct *vma, unsigned long addr, unsigned long *pfn)
{
	struct follow_pfnmap_args args = { .vma = vma, .address = addr };
	int ret = follow_pfnmap_start(&args);

	if (ret)
		return ret;
	*pfn = args.pfn;
	follow_pfnmap_end(&args);
	return 0;
}
#include <linux/timer.h>
#include <linux/xarray.h>
#include <linux/idr.h>
#include <linux/slab.h>
/*
 * 4.14 setup_timer(timer, fn(unsigned long), data): timer_setup() callbacks receive the timer, so keep
 * (fn, data) per timer in a per-translation-unit xarray and dispatch through a trampoline.
 */
struct ch6n_tm_ent {
	void (*fn)(unsigned long);
	unsigned long data;
};
static DEFINE_XARRAY(ch6n_tm_xa);
static inline void ch6n_tm_tramp(struct timer_list *t)
{
	struct ch6n_tm_ent *e = xa_load(&ch6n_tm_xa, (unsigned long)t);

	if (e)
		e->fn(e->data);
}
static inline void ch6n_setup_timer_f(struct timer_list *t, void (*fn)(unsigned long), unsigned long data,
				      unsigned int flags)
{
	struct ch6n_tm_ent *e = kmalloc(sizeof(*e), GFP_ATOMIC), *old;

	if (e) {
		e->fn = fn;
		e->data = data;
		old = xa_store(&ch6n_tm_xa, (unsigned long)t, e, GFP_ATOMIC);
		if (!xa_is_err(old))
			kfree(old);
	}
	timer_setup(t, ch6n_tm_tramp, flags);
}
#define setup_timer(t, fn, d)	ch6n_setup_timer_f(t, (void (*)(unsigned long))(fn), (unsigned long)(d), 0)
#define setup_deferrable_timer(t, fn, d) \
	ch6n_setup_timer_f(t, (void (*)(unsigned long))(fn), (unsigned long)(d), TIMER_DEFERRABLE)

static inline int ida_pre_get(struct ida *ida, gfp_t gfp) { return 1; }
static inline int ida_get_new_above(struct ida *ida, int start, int *id)
{
	int r = ida_alloc_min(ida, start, GFP_KERNEL);

	if (r < 0)
		return r;
	*id = r;
	return 0;
}
#define ida_get_new(ida, id)	ida_get_new_above(ida, 0, id)
#define ida_remove(ida, id)	ida_free(ida, id)
#include <linux/plist.h>
#define PTR_RET(p)			PTR_ERR_OR_ZERO(p)
/* vendor page flag (PG_iommu) of the 4.14 MTK mm patch: no equivalent, only a debug marker */
#define SetPageIommu(p)			do { } while (0)
#define ClearPageIommu(p)		do { } while (0)
#define PageIommu(p)			0
#include <linux/mm.h>
/*
 * Maintenance on a *user* virtual range, through the linear alias of each page.
 * ION mmaps are VM_PFNMAP, which GUP refuses, so walk the page tables for those.
 */
static inline void ch6n_user_dcache_page(unsigned long pfn, unsigned long off,
					 size_t n, int op)
{
	phys_addr_t pa = PFN_PHYS(pfn) + off;

	if (!pfn_valid(pfn))
		return;
	if (op != 2)
		ch6n_dma_sync_phys(pa, n, false);
	if (op != 0)
		ch6n_dma_sync_phys(pa, n, true);
}
static inline void ch6n_user_dcache_op(unsigned long start, size_t size, int op)
{
	unsigned long end = start + size;

	while (start < end) {
		struct vm_area_struct *vma;
		struct page *pg;
		unsigned long off = start & ~PAGE_MASK, n = min_t(unsigned long, PAGE_SIZE - off, end - start);
		unsigned long pfn;
		bool pfnmap = false;

		mmap_read_lock(current->mm);
		vma = vma_lookup(current->mm, start);
		if (vma && (vma->vm_flags & (VM_IO | VM_PFNMAP))) {
			pfnmap = true;
			if (!follow_pfn(vma, start & PAGE_MASK, &pfn))
				ch6n_user_dcache_page(pfn, off, n, op);
		}
		mmap_read_unlock(current->mm);

		if (!pfnmap && pin_user_pages_fast(start & PAGE_MASK, 1, 0, &pg) == 1) {
			ch6n_user_dcache_page(page_to_pfn(pg), off, n, op);
			unpin_user_page(pg);
		}
		start += n;
	}
}
#define __clean_dcache_user_area(p, n)	ch6n_user_dcache_op((unsigned long)(p), n, 0)
#define __flush_dcache_user_area(p, n)	ch6n_user_dcache_op((unsigned long)(p), n, 1)
#define __inval_dcache_user_area(p, n)	ch6n_user_dcache_op((unsigned long)(p), n, 2)
#include <linux/of.h>
#include <linux/string.h>
/* early_param() cannot be used from a module: look the option up in the DT /chosen/bootargs instead (kmalloc'd copy) */
static inline char *ch6n_cmdline_get(const char *key)
{
	struct device_node *n = of_find_node_by_path("/chosen");
	const char *args, *p;
	size_t kl = strlen(key), vl;
	char *out;

	if (!n || of_property_read_string(n, "bootargs", &args)) {
		of_node_put(n);
		return NULL;
	}
	of_node_put(n);
	for (p = args; (p = strstr(p, key)); p += kl) {
		if ((p == args || p[-1] == ' ') && (p[kl] == '=' || p[kl] == ' ' || !p[kl])) {
			p += kl;
			if (*p == '=')
				p++;
			vl = strcspn(p, " ");
			out = kstrndup(p, vl, GFP_KERNEL);
			return out;
		}
	}
	return NULL;
}
#include <linux/of_gpio.h>
#include <linux/of.h>
#ifndef OF_GPIO_ACTIVE_LOW
enum of_gpio_flags {
	OF_GPIO_ACTIVE_LOW = 0x1,
	OF_GPIO_SINGLE_ENDED = 0x2,
	OF_GPIO_OPEN_DRAIN = 0x4,
	OF_GPIO_TRANSITORY = 0x8,
	OF_GPIO_PULL_UP = 0x10,
	OF_GPIO_PULL_DOWN = 0x20,
	OF_GPIO_PULL_DISABLE = 0x40,
};
#endif
static inline int of_get_named_gpio_flags(const struct device_node *np, const char *list_name, int index,
					  enum of_gpio_flags *flags)
{
	if (flags) {
		struct of_phandle_args a;

		*flags = 0;
		if (!of_parse_phandle_with_args(np, list_name, "#gpio-cells", index, &a)) {
			if (a.args_count > 1)
				*flags = a.args[1];
			of_node_put(a.np);
		}
	}
	return of_get_named_gpio(np, list_name, index);
}
#include <linux/thermal.h>
#include <linux/device.h>
/*
 * 4.14 thermal core patch: thermal_cooling_device_ops.get_available + sysfs "available" file. GKI's ops struct has no
 * such member, so the sysfs attribute is attached by the registering driver (rule in autofix rewrites
 * thermal_cooling_device_register(..., &ops) to ch6n_cdev_register_av(..., &ops, get_available)).
 */
#define THERMAL_AVAILABLE_STATE_LENGTH	512
struct ch6n_cdev_av {
	struct device_attribute attr;
	struct thermal_cooling_device *cdev;
	int (*fn)(struct thermal_cooling_device *cdev, char *available);
};
static inline ssize_t ch6n_cdev_av_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct ch6n_cdev_av *a = container_of(attr, struct ch6n_cdev_av, attr);
	char st[THERMAL_AVAILABLE_STATE_LENGTH] = {0};
	int ret = a->fn(a->cdev, st);

	return ret ? ret : sprintf(buf, "%s\n", st);
}
static inline struct thermal_cooling_device *
ch6n_cdev_register_av(const char *type, void *devdata, const struct thermal_cooling_device_ops *ops,
		      int (*get_available)(struct thermal_cooling_device *, char *))
{
	struct thermal_cooling_device *cdev = thermal_cooling_device_register(type, devdata, ops);
	struct ch6n_cdev_av *a;

	if (IS_ERR(cdev) || !get_available)
		return cdev;
	a = kzalloc(sizeof(*a), GFP_KERNEL);
	if (!a)
		return cdev;
	a->cdev = cdev;
	a->fn = get_available;
	sysfs_attr_init(&a->attr.attr);
	a->attr.attr.name = "available";
	a->attr.attr.mode = 0444;
	a->attr.show = ch6n_cdev_av_show;
	if (device_create_file(&cdev->device, &a->attr))
		kfree(a);
	return cdev;
}
#include <linux/thermal.h>
/* 4.14 struct thermal_zone_device_ops (see ch6n/thermal_compat.h for the adapter) */
struct ch6n_tz_ops {
	int (*bind)(struct thermal_zone_device *, struct thermal_cooling_device *);
	int (*unbind)(struct thermal_zone_device *, struct thermal_cooling_device *);
	int (*get_temp)(struct thermal_zone_device *, int *);
	int (*set_trips)(struct thermal_zone_device *, int, int);
	int (*get_mode)(struct thermal_zone_device *, enum thermal_device_mode *);
	int (*set_mode)(struct thermal_zone_device *, enum thermal_device_mode);
	int (*get_trip_type)(struct thermal_zone_device *, int, enum thermal_trip_type *);
	int (*get_trip_temp)(struct thermal_zone_device *, int, int *);
	int (*set_trip_temp)(struct thermal_zone_device *, int, int);
	int (*get_trip_hyst)(struct thermal_zone_device *, int, int *);
	int (*set_trip_hyst)(struct thermal_zone_device *, int, int);
	int (*get_crit_temp)(struct thermal_zone_device *, int *);
	int (*set_emul_temp)(struct thermal_zone_device *, int);
	int (*get_trend)(struct thermal_zone_device *, int, enum thermal_trend *);
	int (*notify)(struct thermal_zone_device *, int, enum thermal_trip_type);
};
static inline void *ch6n_tz_priv(struct thermal_zone_device *tz) { return thermal_zone_device_priv(tz); }
void ch6n_tz_set_polling(struct thermal_zone_device *tz, int ms);
void ch6n_tz_poll_cancel(struct thermal_zone_device *tz);
int *ch6n_tz_temp_ptr(struct thermal_zone_device *tz);
void ch6n_tz_poll_mod(struct thermal_zone_device *tz, unsigned long delay_jiffies); /* defined in the thermal monitor TU */
static inline int thermal_zone_unbind_cooling_device(struct thermal_zone_device *tz, int trip,
						     struct thermal_cooling_device *cdev)
{
	return 0; /* the 6.x core unbinds every instance when the cooling device goes away */
}
/* 4.14 struct thermal_cooling_device_ops (get_available + the old get_requested_power) used by the MTK cooler wrappers */
struct ch6n_cdev_ops {
	int (*get_max_state)(struct thermal_cooling_device *, unsigned long *);
	int (*get_cur_state)(struct thermal_cooling_device *, unsigned long *);
	int (*set_cur_state)(struct thermal_cooling_device *, unsigned long);
	int (*get_available)(struct thermal_cooling_device *, char *);
	int (*get_requested_power)(struct thermal_cooling_device *, struct thermal_zone_device *, u32 *);
	int (*state2power)(struct thermal_cooling_device *, struct thermal_zone_device *, unsigned long, u32 *);
	int (*power2state)(struct thermal_cooling_device *, struct thermal_zone_device *, u32, unsigned long *);
};
#include <linux/mm_inline.h>
#include <linux/stacktrace.h>
/* vma_get_anon_name() -> anon_vma_name(vma)->name */
static inline const char *ch6n_vma_anon_name(struct vm_area_struct *vma)
{
	struct anon_vma_name *n = anon_vma_name(vma);

	return n ? n->name : NULL;
}
#define vma_get_anon_name(v)		ch6n_vma_anon_name(v)
/* arm has FIQ, arm64 doesn't (GIC FIQ is never used by the kernel) */
#define local_fiq_disable()		do { } while (0)
#define local_fiq_enable()		do { } while (0)
/* old struct stack_trace (removed in 5.2): the vendor walkers fill entries[] themselves */
struct stack_trace {
	unsigned int nr_entries, max_entries;
	unsigned long *entries;
	int skip;
};
static inline void save_stack_trace_tsk(struct task_struct *tsk, struct stack_trace *trace)
{
	unsigned int n = stack_trace_save_tsk(tsk, trace->entries + trace->nr_entries,
					      trace->max_entries - trace->nr_entries, trace->skip);

	trace->nr_entries += n;
}
static inline void save_stack_trace(struct stack_trace *trace)
{
	unsigned int n = stack_trace_save(trace->entries + trace->nr_entries,
					  trace->max_entries - trace->nr_entries, trace->skip);

	trace->nr_entries += n;
}
#include <linux/kernel.h>
#include <linux/trace_events.h>
/* 4.14 event_trace_printk(ip, fmt, ...) from trace_events.h (systrace marker writes) */
#ifndef event_trace_printk
#define event_trace_printk(ip, fmt, args...)	__trace_printk(ip, fmt, ##args)
#endif
#ifndef from_timer
#define from_timer(var, callback_timer, timer_fieldname) timer_container_of(var, callback_timer, timer_fieldname)
#endif
#include <linux/random.h>
#define get_random_int()		get_random_u32()
#define get_random_long()		get_random_u64()
#include <linux/of.h>
#include <linux/of_fdt.h>	/* declares the (unexported, __init) originals: include first, then rename ours */
/*
 * Early (flat DT) helpers are __init and unavailable to modules.  The vendor scan callbacks only use
 * (node, uname, depth, data) + of_get_flat_dt_prop()/of_flat_dt_is_compatible(): emulate them on the
 * unflattened tree where "node" is a struct device_node * cast to unsigned long.
 */
static inline int ch6n_of_scan_flat_dt(int (*it)(unsigned long node, const char *uname, int depth, void *data), void *data)
{
	struct device_node *np;
	int rc = 0;

	for (np = of_find_all_nodes(NULL); np; np = of_find_all_nodes(np)) {
		const char *uname = kbasename(np->full_name);
		const struct device_node *p;
		int depth = 0;

		/* full_name is only the node's own name: count the parents (root is depth 0) */
		for (p = np->parent; p; p = p->parent)
			depth++;
		rc = it((unsigned long)np, uname, depth, data);
		if (rc) {
			of_node_put(np);
			break;
		}
	}
	return rc;
}
static inline const void *ch6n_of_get_flat_dt_prop(unsigned long node, const char *name, int *size)
{
	return of_get_property((const struct device_node *)node, name, size);
}
static inline int ch6n_of_flat_dt_is_compatible(unsigned long node, const char *compat)
{
	return of_device_is_compatible((const struct device_node *)node, compat);
}
static inline unsigned long ch6n_of_get_flat_dt_root(void)
{
	return (unsigned long)of_root;
}
static inline u64 ch6n_dt_next_cell(int s, const __be32 **cellp)
{
	const __be32 *p = *cellp;
	u64 r = 0;

	*cellp = p + s;
	while (s--)
		r = (r << 32) | be32_to_cpu(*p++);
	return r;
}
#define of_scan_flat_dt			ch6n_of_scan_flat_dt
#define of_get_flat_dt_prop		ch6n_of_get_flat_dt_prop
#define of_flat_dt_is_compatible	ch6n_of_flat_dt_is_compatible
#define of_get_flat_dt_root		ch6n_of_get_flat_dt_root
#define dt_mem_next_cell(s, cellp)	ch6n_dt_next_cell(s, cellp)
#define dt_root_addr_cells		2
#define dt_root_size_cells		2
#include <linux/sched/debug.h>
#include <linux/reboot.h>
#include <linux/dcache.h>
#include <linux/mm.h>
/* show_stack() is not exported to modules: print the saved kernel stack of @tsk (current when NULL) */
static inline void ch6n_show_stack(struct task_struct *tsk, unsigned long *sp, const char *loglvl)
{
	unsigned long ents[48];
	unsigned int n, i;

	n = stack_trace_save_tsk(tsk ?: current, ents, ARRAY_SIZE(ents), 0);
	printk("%sCall trace:\n", loglvl);
	for (i = 0; i < n; i++)
		printk("%s %pS\n", loglvl, (void *)ents[i]);
}
#undef show_stack
#define show_stack(t, sp, lvl)		ch6n_show_stack(t, sp, lvl)
#define tracing_record_cmdline(t)	do { } while (0)
#define do_send_sig_info(sig, info, p, type)	send_sig_info(sig, info, p)
/* dentry_path() (not exported): compose "/a/b" from d_name parents */
static inline char *ch6n_dentry_path(struct dentry *dentry, char *buf, int buflen)
{
	char *end = buf + buflen;
	struct dentry *d = dget(dentry), *p;

	*--end = '\0';
	while (d && d != d->d_parent) {
		int l = d->d_name.len;

		if (end - buf < l + 1) {
			dput(d);
			return ERR_PTR(-ENAMETOOLONG);
		}
		end -= l;
		memcpy(end, d->d_name.name, l);
		*--end = '/';
		p = dget_parent(d);
		dput(d);
		d = p;
	}
	dput(d);
	if (*end == '\0')
		*--end = '/';
	return end;
}
#define dentry_path(d, b, l)		ch6n_dentry_path(d, b, l)
#define show_pte(mm, addr)		do { } while (0)
#include <linux/suspend.h>
/* pm_mutex (kernel/power/main.c) -> lock_system_sleep(); the flags live in a per-TU variable (lock+unlock are in the same file) */
static unsigned int ch6n_pm_flags;
#define ch6n_pm_lock()		do { ch6n_pm_flags = lock_system_sleep(); } while (0)
#define ch6n_pm_unlock()	unlock_system_sleep(ch6n_pm_flags)
#include <linux/gpio.h>
#ifndef GPIOF_DIR_OUT
#define GPIOF_DIR_OUT	(0 << 0)
#endif
#ifndef GPIOF_DIR_IN
#define GPIOF_DIR_IN	(1 << 0)
#endif
#ifndef GPIOF_INIT_LOW
#define GPIOF_INIT_LOW	(0 << 1)
#endif
#ifndef GPIOF_INIT_HIGH
#define GPIOF_INIT_HIGH	(1 << 1)
#endif
#ifndef GPIOF_IN
#define GPIOF_IN	(GPIOF_DIR_IN)
#endif
#ifndef GPIOF_OUT_INIT_LOW
#define GPIOF_OUT_INIT_LOW	(GPIOF_DIR_OUT | GPIOF_INIT_LOW)
#endif
#ifndef GPIOF_OUT_INIT_HIGH
#define GPIOF_OUT_INIT_HIGH	(GPIOF_DIR_OUT | GPIOF_INIT_HIGH)
#endif

/* arm64 suspend timing comes from the nonstop arch timer: the RTC is not consulted on resume */
#define ch6n_rtc_skipresume()	(true)
#include <linux/mmzone.h>
/* first_online_pgdat()/next_zone() are not exported: this is a !NUMA kernel, the only node is contig_page_data */
#undef for_each_populated_zone
#define for_each_populated_zone(zone)						\
	for (zone = contig_page_data.node_zones;				\
	     zone < contig_page_data.node_zones + MAX_NR_ZONES; zone++)	\
		if (!populated_zone(zone)) ; else
#undef for_each_zone
#define for_each_zone(zone)							\
	for (zone = contig_page_data.node_zones;				\
	     zone < contig_page_data.node_zones + MAX_NR_ZONES; zone++)
#include <linux/fb.h>
/* CONFIG_FB=y is part of ch6n.fragment: the real fb notifier chain is used */
struct kobject *ch6n_power_kobj(void);		/* /sys/power (pm_qos_compat module) */
unsigned long ch6n_kallsyms_lookup_name(const char *name);
#include <linux/context_tracking.h>
#define rcu_irq_enter_irqson()		ct_irq_enter_irqson()
#define rcu_irq_exit_irqson()		ct_irq_exit_irqson()
/* arch cpuidle helper not exported: resolve it once through the ch6n kallsyms trick */
static inline int arm_cpuidle_suspend(int index)
{
	static int (*fn)(int);

	if (!fn)
		fn = (void *)ch6n_kallsyms_lookup_name("arm_cpuidle_suspend");
	return fn ? fn(index) : -ENODEV;
}
/* vendor tracepoint of the 4.14 power events */
#ifndef RCU_NONIDLE
#define RCU_NONIDLE(a) do { ct_irq_enter_irqson(); a; ct_irq_exit_irqson(); } while (0)
#endif
static inline void ch6n_ipi_nop(void *unused) { }
#ifndef FB_EVENT_BLANK
#define FB_EVENT_MODE_CHANGE		0x01
#define FB_EVENT_BLANK			0x09
#define FB_EARLY_EVENT_BLANK		0x10
#define FB_R_EARLY_EVENT_BLANK		0x11
#endif
/* struct idle_state lived in 4.14 kernel/sched/sched.h (EAS energy model) */
struct idle_state {
	unsigned long power;
};
/* proc_ops twin of DEFINE_SIMPLE_ATTRIBUTE (proc inode keeps its data in pde_data()) */
#define CH6N_PROC_ATTR(__name, __get, __set, __fmt)					\
static int __name ## _popen(struct inode *inode, struct file *file)			\
{											\
	struct inode local_inode = *inode;						\
	local_inode.i_private = pde_data(inode);					\
	return simple_attr_open(&local_inode, file, __get, __set, __fmt);		\
}											\
static const struct proc_ops __name ## _pops = {					\
	.proc_open = __name ## _popen,							\
	.proc_release = simple_attr_release,						\
	.proc_read = simple_attr_read,							\
	.proc_write = simple_attr_write,						\
	.proc_lseek = generic_file_llseek,						\
}
static inline int arm_cpuidle_init(unsigned int cpu)
{
	static int (*fn)(unsigned int);

	if (!fn)
		fn = (void *)ch6n_kallsyms_lookup_name("arm_cpuidle_init");
	return fn ? fn(cpu) : -ENODEV;
}
#ifndef strlcpy
#define strlcpy(d, s, n) strscpy(d, s, n)
#endif
#ifndef rtc_time_to_tm
#include <linux/rtc.h>
#define rtc_time_to_tm(t, tm) rtc_time64_to_tm((time64_t)(t), (tm))
#endif
#ifndef mmc_card_cmdq
#define mmc_card_cmdq(c) ((c)->host->cqe_enabled) /* cqhci hardware queue active */
#endif
#ifndef MMC_CAP2_NMCARD
#define MMC_CAP2_NMCARD 0 /* vendor nano-memory-card cap */
#endif
#ifndef MMC_CAP_ERASE
#define MMC_CAP_ERASE 0 /* always on since 4.x core */
#endif
#include <linux/spi/spi.h>
#ifndef spi_master_get_devdata
#define spi_master_get_devdata spi_controller_get_devdata
#define spi_master_set_devdata spi_controller_set_devdata
#define spi_master_get spi_controller_get
#define spi_master_put spi_controller_put
#define spi_register_master spi_register_controller
#define spi_unregister_master spi_unregister_controller
#define spi_alloc_master(dev, sz) __spi_alloc_controller(dev, sz, false)
#define spi_master spi_controller
#endif
#include <media/v4l2-mem2mem.h>
/* 4.14 m2m helpers returned struct vb2_buffer *; 6.x return struct vb2_v4l2_buffer * */
static inline struct vb2_buffer *ch6n_vb(struct vb2_v4l2_buffer *b) { return b ? &b->vb2_buf : NULL; }
#define ch6n_m2m_next_src_buf(c) ch6n_vb(v4l2_m2m_next_src_buf(c))
#define ch6n_m2m_next_dst_buf(c) ch6n_vb(v4l2_m2m_next_dst_buf(c))
#define ch6n_m2m_last_src_buf(c) ch6n_vb(v4l2_m2m_last_src_buf(c))
#define ch6n_m2m_last_dst_buf(c) ch6n_vb(v4l2_m2m_last_dst_buf(c))
#define ch6n_m2m_src_buf_remove(c) ch6n_vb(v4l2_m2m_src_buf_remove(c))
#define ch6n_m2m_dst_buf_remove(c) ch6n_vb(v4l2_m2m_dst_buf_remove(c))
#include <linux/file.h>
#include <linux/fdtable.h>
#include <linux/sched/task.h>
/*
 * 4.14 let drivers poke another task's fd table (get_files_struct/__alloc_fd/__fd_install/__close_fd).
 * 6.x only operates on current->files, so run the operation with current->files temporarily
 * pointing at the target table.
 */
static inline struct files_struct *ch6n_get_files_struct(struct task_struct *t)
{
	struct files_struct *f;

	task_lock(t);
	f = t->files;
	if (f)
		atomic_inc(&f->count);
	task_unlock(t);
	return f;
}
static inline int ch6n_fd_install_in(struct files_struct *f, struct file *file, unsigned int flags)
{
	struct files_struct *old = current->files;
	int fd;

	task_lock(current);
	current->files = f;
	task_unlock(current);
	fd = get_unused_fd_flags(flags);
	if (fd >= 0)
		fd_install(fd, file);
	task_lock(current);
	current->files = old;
	task_unlock(current);
	return fd;
}
static inline void ch6n_close_fd_in(struct files_struct *f, unsigned int fd)
{
	struct files_struct *old = current->files;
	struct file *file;

	task_lock(current);
	current->files = f;
	task_unlock(current);
	file = file_close_fd(fd);
	if (file)
		fput(file);
	task_lock(current);
	current->files = old;
	task_unlock(current);
}
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <uapi/linux/input-event-codes.h>
/* vendor key codes added to the 4.14 uapi */
#ifndef KEY_TABLE0
#define KEY_TABLE0 249
#endif
#ifndef KEY_TABLE1
#define KEY_TABLE1 250
#endif
static inline int gpio_set_debounce(unsigned int gpio, unsigned int debounce)
{
	return gpiod_set_debounce(gpio_to_desc(gpio), debounce);
}
/* kallsyms_lookup_name() is not exported: route through the kprobe-based lookup in pm_qos_compat */
unsigned long ch6n_kallsyms_lookup_name(const char *name);
#define kallsyms_lookup_name ch6n_kallsyms_lookup_name
#endif
