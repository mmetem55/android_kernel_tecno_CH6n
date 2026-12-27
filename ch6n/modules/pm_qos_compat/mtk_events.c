// SPDX-License-Identifier: GPL-2.0
/*
 * MTK vendor tracepoints (trace/events/mtk_events.h). Defined in kernel/trace/trace.c in 4.14; here the
 * pm_qos_compat base module owns them so every other ch6n module can use trace_<event>().
 */
#define CREATE_TRACE_POINTS
#include <trace/events/mtk_events.h>
#include <linux/module.h>

EXPORT_TRACEPOINT_SYMBOL_GPL(tracing_on);
EXPORT_TRACEPOINT_SYMBOL_GPL(cpu_hotplug);
EXPORT_TRACEPOINT_SYMBOL_GPL(irq_entry);
EXPORT_TRACEPOINT_SYMBOL_GPL(irq_exit);
EXPORT_TRACEPOINT_SYMBOL_GPL(gpu_freq);
EXPORT_TRACEPOINT_SYMBOL_GPL(ppm_update);
EXPORT_TRACEPOINT_SYMBOL_GPL(ppm_user_setting);
EXPORT_TRACEPOINT_SYMBOL_GPL(ppm_hica);
EXPORT_TRACEPOINT_SYMBOL_GPL(ppm_overutil_update);
EXPORT_TRACEPOINT_SYMBOL_GPL(ppm_limit_callback_update);
EXPORT_TRACEPOINT_SYMBOL_GPL(hps_update);
EXPORT_TRACEPOINT_SYMBOL_GPL(sched_update);
EXPORT_TRACEPOINT_SYMBOL_GPL(sspm_ipi);
EXPORT_TRACEPOINT_SYMBOL_GPL(trigger_lowmem_hint);
EXPORT_TRACEPOINT_SYMBOL_GPL(lowmem_hint_uevent);
EXPORT_TRACEPOINT_SYMBOL_GPL(perf_index_s);
EXPORT_TRACEPOINT_SYMBOL_GPL(perf_index_l);
EXPORT_TRACEPOINT_SYMBOL_GPL(swpm_power);
