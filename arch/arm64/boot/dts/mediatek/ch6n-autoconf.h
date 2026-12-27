/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Kernel configuration symbols the device tree sources test with #if/#ifdef.
 * Values are those of the stock CH6n 4.14.186 kernel (.config embedded in its Image); symbols
 * that are unset there are left undefined.
 */
#ifndef _CH6N_AUTOCONF_H
#define _CH6N_AUTOCONF_H

/* CONFIG_CHARGER_RT9471 is not set */
/* CONFIG_FPGA_EARLY_PORTING is not set */
/* CONFIG_MICROTRUST_TEE_SUPPORT is not set */
#define CONFIG_MTK_CAM_SECURITY_SUPPORT 1
#define CONFIG_MTK_ENABLE_GENIEZONE 1
#define CONFIG_MTK_GAUGE_VERSION 30
/* CONFIG_MTK_GMO_RAM_OPTIMIZE is not set */
/* CONFIG_MTK_IOMMU_V2 is not set */
#define CONFIG_MTK_M4U 1
/* CONFIG_MTK_MET_MEM_ALLOC is not set */
/* CONFIG_MTK_SEC_VIDEO_PATH_SUPPORT is not set */
/* CONFIG_TARGET_PRODUCT_SHIVACOMMON is not set */

#endif
