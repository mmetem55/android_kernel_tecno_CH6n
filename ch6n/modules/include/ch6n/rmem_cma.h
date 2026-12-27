/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Modules cannot use RESERVEDMEM_OF_DECLARE() / cma_init_reserved_mem() (boot-time only).
 * The reserved-memory node must be `compatible = "shared-dma-pool"; reusable;` in the DT so the
 * core creates the CMA area; the module then picks the struct cma / reserved_mem up at runtime.
 */
#ifndef __CH6N_RMEM_CMA_H__
#define __CH6N_RMEM_CMA_H__
#include <linux/of.h>
#include <linux/cma.h>
#include <linux/of_reserved_mem.h>

/* @compat is the 4.14 vendor compatible of the reserved-memory node (the node must also list shared-dma-pool) */
static inline struct reserved_mem *ch6n_rmem_find(const char *compat)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, compat);
	struct reserved_mem *rmem;

	if (!np)
		return NULL;
	rmem = of_reserved_mem_lookup(np);
	of_node_put(np);
	return rmem;
}

static inline struct cma *ch6n_rmem_cma(struct reserved_mem *rmem)
{
	return rmem ? rmem->priv : NULL;
}
#endif
