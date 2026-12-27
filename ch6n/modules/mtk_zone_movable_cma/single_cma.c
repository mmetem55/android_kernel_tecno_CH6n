/*
 * Copyright (C) 2016 MediaTek Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See http://www.gnu.org/licenses/gpl-2.0.html for more details.
 */
#undef pr_fmt
#define pr_fmt(fmt) "ZMC: " fmt
#define CONFIG_MTK_ZONE_MOVABLE_CMA_DEBUG

#include <linux/types.h>
#include <linux/of.h>
#include <linux/mm.h>
#include <linux/of_reserved_mem.h>
#include <linux/cma.h>
#include <linux/printk.h>
#include <linux/memblock.h>
#include <linux/page-isolation.h>

#include <linux/module.h>
#include <linux/mmzone.h>
#include <ch6n/rmem_cma.h>
#include "mt-plat/mtk_meminfo.h"
#include "single_cma.h"

/*
 * GKI port: the 4.14 vendor ZONE_MOVABLE_CMA zone / boot-time rmem splitting does not exist on 6.18.
 * The "mediatek,zone_movable_cma" reserved-memory region is provided by the core as one CMA area
 * (DT: shared-dma-pool + reusable; CMA pageblocks are movable-only, which is what the zone gave us).
 * Users (ssmr, ...) register their single_cma_registration at runtime and share that area.
 */
static struct cma *zmc_cma;
static struct reserved_mem *zmc_rmem;
static phys_addr_t movable_min = ULONG_MAX;
static phys_addr_t movable_max;

phys_addr_t zmc_max_zone_dma_phys = 0x100000000ULL;
EXPORT_SYMBOL(zmc_max_zone_dma_phys);

bool zmc_reserved_mem_inited;
EXPORT_SYMBOL(zmc_reserved_mem_inited);

int zmc_register(struct single_cma_registration *p)
{
	phys_addr_t base, size;

	if (!zmc_cma)
		return -ENODEV;
	if (p->preinit && p->preinit(zmc_rmem))
		return -ENOSPC;
	base = zmc_rmem->base;
	size = zmc_rmem->size;
	movable_min = min(movable_min, base);
	movable_max = max(movable_max, base + size);
	if (p->init)
		p->init(zmc_cma);
	pr_info("::[PASS]: %s[%pa-%pa]\n", p->name, &base, &size);
	return 0;
}
EXPORT_SYMBOL_GPL(zmc_register);

bool is_zmc_inited(void)
{
	return zmc_reserved_mem_inited;
}
EXPORT_SYMBOL(is_zmc_inited);

phys_addr_t zmc_base(void)
{
	return zmc_rmem ? zmc_rmem->base : 0;
}
EXPORT_SYMBOL(zmc_base);

phys_addr_t zmc_size(void)
{
	return zmc_rmem ? zmc_rmem->size : 0;
}
EXPORT_SYMBOL(zmc_size);

void zmc_get_range(phys_addr_t *base, phys_addr_t *size)
{
	if (movable_max > movable_min) {
		*base = movable_min;
		*size = movable_max - movable_min;
	} else {
		*base = *size = 0;
	}
}
EXPORT_SYMBOL(zmc_get_range);

/* free non-CMA pages must cover the request plus a watermark (the 4.14 per-zone loop needs private zone iterators) */
static bool system_mem_status_ok(unsigned long count)
{
	unsigned long free = global_zone_page_state(NR_FREE_PAGES) - global_zone_page_state(NR_FREE_CMA_PAGES);
	unsigned long high_wmark = (unsigned long)(totalram_pages() / 100); /* ~1% reserve, min_free_kbytes is not exported */

	pr_info("%s: free(%lu) high(%lu) count(%lu)\n", __func__, free, high_wmark, count);
	return free >= high_wmark + count;
}

struct page *zmc_cma_alloc(struct cma *cma, int count,
		unsigned int align, struct single_cma_registration *p)
{
	if (p->prio >= ZMC_CHECK_MEM_STAT && !system_mem_status_ok(count)) {
		pr_info("%s: mem status is not ok\n", __func__);
		return NULL;
	}
	zmc_notifier_call_chain(ZMC_EVENT_ALLOC_MOVABLE, NULL);
	return cma_alloc(cma, count, align, false);
}
EXPORT_SYMBOL(zmc_cma_alloc);

bool zmc_cma_release(struct cma *cma, struct page *pages, int count)
{
	return cma_release(cma, pages, count);
}
EXPORT_SYMBOL(zmc_cma_release);

static int __init zmc_module_init(void)
{
	zmc_rmem = ch6n_rmem_find("mediatek,zone_movable_cma");
	zmc_cma = ch6n_rmem_cma(zmc_rmem);
	if (!zmc_cma) {
		pr_info("no CMA-backed zone_movable_cma region in DT (needs shared-dma-pool + reusable)\n");
		return 0;
	}
	zmc_reserved_mem_inited = true;
	pr_info("%s: base %pa size %pa\n", __func__, &zmc_rmem->base, &zmc_rmem->size);
	return 0;
}
module_init(zmc_module_init);
MODULE_LICENSE("GPL");
