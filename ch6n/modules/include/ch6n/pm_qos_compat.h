/* SPDX-License-Identifier: GPL-2.0 */
/* 4.14 MediaTek pm_qos classes/API (removed upstream) provided by modules/pm_qos_compat. */
#ifndef __CH6N_PM_QOS_COMPAT_H__
#define __CH6N_PM_QOS_COMPAT_H__
#include <linux/pm_qos.h>
#include <linux/pm_runtime.h>
#include <linux/types.h>
#include <linux/notifier.h>
#include <linux/plist.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>

enum ch6n_pm_qos_class {
	PM_QOS_RESERVED,
	PM_QOS_CPU_DMA_LATENCY,
	PM_QOS_NETWORK_LATENCY,
	PM_QOS_NETWORK_THROUGHPUT,
	PM_QOS_MEMORY_BANDWIDTH,
	PM_QOS_CPU_MEMORY_BANDWIDTH,
	PM_QOS_GPU_MEMORY_BANDWIDTH,
	PM_QOS_MM_MEMORY_BANDWIDTH,
	PM_QOS_MD_PERI_MEMORY_BANDWIDTH,
	PM_QOS_OTHER_MEMORY_BANDWIDTH,
	PM_QOS_MM0_BANDWIDTH_LIMITER,
	PM_QOS_MM1_BANDWIDTH_LIMITER,
	PM_QOS_DDR_OPP,
	PM_QOS_EMI_OPP,
	PM_QOS_VCORE_OPP,
	PM_QOS_VCORE_DVFS_FIXED_OPP,
	PM_QOS_SCP_VCORE_REQUEST,
	PM_QOS_POWER_MODEL_DDR_REQUEST,
	PM_QOS_POWER_MODEL_VCORE_REQUEST,
	PM_QOS_VCORE_DVFS_FORCE_OPP,
	PM_QOS_DISP_FREQ,
	PM_QOS_MDP_FREQ,
	PM_QOS_VDEC_FREQ,
	PM_QOS_VENC_FREQ,
	PM_QOS_IMG_FREQ,
	PM_QOS_CAM_FREQ,
	PM_QOS_DPE_FREQ,
	PM_QOS_ISP_HRT_BANDWIDTH,
	PM_QOS_APU_MEMORY_BANDWIDTH,
	PM_QOS_VVPU_OPP,
	PM_QOS_NUM_CLASSES,
};
#undef PM_QOS_DEFAULT_VALUE
#define PM_QOS_DEFAULT_VALUE	(-1)
#ifndef PM_QOS_NETWORK_THROUGHPUT_DEFAULT_VALUE
#define PM_QOS_NETWORK_THROUGHPUT_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_CPU_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_CPU_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_GPU_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_GPU_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_MM_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_MM_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_MD_PERI_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_MD_PERI_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_OTHER_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_OTHER_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_MM_BANDWIDTH_LIMITER_DEFAULT_VALUE
#define PM_QOS_MM_BANDWIDTH_LIMITER_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_DDR_OPP_DEFAULT_VALUE
#define PM_QOS_DDR_OPP_DEFAULT_VALUE 16
#endif
#ifndef PM_QOS_EMI_OPP_DEFAULT_VALUE
#define PM_QOS_EMI_OPP_DEFAULT_VALUE 16
#endif
#ifndef PM_QOS_VCORE_OPP_DEFAULT_VALUE
#define PM_QOS_VCORE_OPP_DEFAULT_VALUE 16
#endif
#ifndef PM_QOS_VCORE_DVFS_FIXED_OPP_DEFAULT_VALUE
#define PM_QOS_VCORE_DVFS_FIXED_OPP_DEFAULT_VALUE 16
#endif
#ifndef PM_QOS_SCP_VCORE_REQUEST_DEFAULT_VALUE
#define PM_QOS_SCP_VCORE_REQUEST_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_POWER_MODEL_DDR_REQUEST_DEFAULT_VALUE
#define PM_QOS_POWER_MODEL_DDR_REQUEST_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_POWER_MODEL_VCORE_REQUEST_DEFAULT_VALUE
#define PM_QOS_POWER_MODEL_VCORE_REQUEST_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_VCORE_DVFS_FORCE_OPP_DEFAULT_VALUE
#define PM_QOS_VCORE_DVFS_FORCE_OPP_DEFAULT_VALUE 32
#endif
#ifndef PM_QOS_MM_FREQ_DEFAULT_VALUE
#define PM_QOS_MM_FREQ_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_ISP_HRT_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_ISP_HRT_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_APU_MEMORY_BANDWIDTH_DEFAULT_VALUE
#define PM_QOS_APU_MEMORY_BANDWIDTH_DEFAULT_VALUE 0
#endif
#ifndef PM_QOS_VVPU_OPP_DEFAULT_VALUE
#define PM_QOS_VVPU_OPP_DEFAULT_VALUE 3
#endif

struct ch6n_pm_qos_request {
	struct plist_node node;
	int pm_qos_class;
	struct delayed_work work;
	char owner[20];
};
#define pm_qos_request ch6n_pm_qos_request

void pm_qos_add_request(struct ch6n_pm_qos_request *req, int pm_qos_class, s32 value);
void pm_qos_update_request(struct ch6n_pm_qos_request *req, s32 new_value);
void pm_qos_update_request_timeout(struct ch6n_pm_qos_request *req, s32 new_value, unsigned long timeout_us);
void pm_qos_remove_request(struct ch6n_pm_qos_request *req);
int pm_qos_request(int pm_qos_class);
int pm_qos_request_active(struct ch6n_pm_qos_request *req);
int pm_qos_add_notifier(int pm_qos_class, struct notifier_block *nb);
int pm_qos_remove_notifier(int pm_qos_class, struct notifier_block *nb);
#endif
