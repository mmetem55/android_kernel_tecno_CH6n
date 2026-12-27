/* SPDX-License-Identifier: GPL-2.0 */
/* Options of the former module mtk_video, now part of mtk_platform. */
#ifndef _CH6N_MEMBER_DEFS_MTK_VIDEO_H
#define _CH6N_MEMBER_DEFS_MTK_VIDEO_H
#define HWGPU_SUPPORT 1
#define NOT_SUPPORT_CABC_HW 1
#define AAL_SUPPORT_KERNEL_API 1
#define CCORR_SUPPORT 1
#define SUPPORT_WCG 1
#define GAMMA_LIGHT 1
#define GAMMA_ROUND_CORNER 1
#define CCORR_TRANSITION 1
#define DEFAULT_MMP_ENABLE 1
#define MET_USER_EVENT_SUPPORT 1
/* Stock: CONFIG_MTK_PQ_COLOR_MODE="DISP" -> -DDISP_COLOR_ON (COLOR0 in the display path). */
#define DISP_COLOR_ON 1
#endif
