#include "ch6n_member_defs.h" /* ch6n member defs */
/*
 * Copyright (C) 2015 MediaTek Inc.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include "mdp_m4u.h"
#ifdef CONFIG_MTK_CMDQ_MBOX_EXT
#include "mdp_cmdq_helper_ext.h"
#else
#include "cmdq_record.h"
#ifndef MDP_META_IN_LEGACY_V2
#include "cmdq_helper_ext.h"
#else
#include "cmdq_core.h"
#endif
#endif
#include <linux/dma-buf.h>
#include <linux/err.h>
#include <linux/slab.h>
#include "m4u.h"
#include "m4u_v2_ext.h"

/*
 * Each mapped fd keeps its dma-buf attached and mapped for the M4U until the
 * job that uses it is gone (the same lifetime the ION handle had).
 */
struct mdp_dmabuf_map_info {
	struct dma_buf *buf;
	struct dma_buf_attachment *att;
	struct sg_table *sgt;
	int port;
	unsigned int mva;
	size_t size;
};

static struct device *g_mdp_dev;

void mdp_dmabuf_set_dev(struct device *dev)
{
	g_mdp_dev = dev;
}

void *mdp_dmabuf_map(int fd, int port, unsigned long *mva)
{
	struct mdp_dmabuf_map_info *m;
	struct port_mva_info_t info = {};
	int ret;

	if (fd <= 0 || !g_mdp_dev)
		return NULL;

	m = kzalloc(sizeof(*m), GFP_KERNEL);
	if (!m)
		return NULL;

	m->buf = dma_buf_get(fd);
	if (IS_ERR(m->buf))
		goto err_free;
	m->att = dma_buf_attach(m->buf, g_mdp_dev);
	if (IS_ERR(m->att))
		goto err_put;
	m->sgt = dma_buf_map_attachment_unlocked(m->att, DMA_BIDIRECTIONAL);
	if (IS_ERR(m->sgt))
		goto err_detach;

	info.emoduleid = port;
	info.buf_size = m->buf->size;
	info.flags = M4U_FLAGS_SG_READY;
	ret = m4u_alloc_mva_sg(&info, m->sgt);
	if (ret < 0 || !info.mva)
		goto err_unmap;

	m->port = port;
	m->mva = info.mva;
	m->size = m->buf->size;
	*mva = m->mva;
	return m;

err_unmap:
	dma_buf_unmap_attachment_unlocked(m->att, m->sgt, DMA_BIDIRECTIONAL);
err_detach:
	dma_buf_detach(m->buf, m->att);
err_put:
	dma_buf_put(m->buf);
err_free:
	kfree(m);
	return NULL;
}

void mdp_dmabuf_unmap(void *handle)
{
	struct mdp_dmabuf_map_info *m = handle;

	if (!m)
		return;
	m4u_dealloc_mva_sg(m->port, m->sgt, m->size, m->mva);
	dma_buf_unmap_attachment_unlocked(m->att, m->sgt, DMA_BIDIRECTIONAL);
	dma_buf_detach(m->buf, m->att);
	dma_buf_put(m->buf);
	kfree(m);
}

MODULE_IMPORT_NS("DMA_BUF");
