// SPDX-License-Identifier: GPL-2.0
//
// mtk-mmap-ion.c  --  Mediatek Audio MMAP Get ION Buffer
//
// Copyright (c) 2017 MediaTek Inc.
// Author: Kai Chieh Chuang <kaichieh.chuang@mediatek.com>

#include <linux/dma-buf.h>
#include <linux/dma-mapping.h>
#include <linux/fcntl.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>

#include "mtk-mmap-ion.h"

/*
 * The AAudio MMAP buffers used to come from the ION carveout heap.  They are
 * now physically contiguous pages exported by a small dma-buf exporter of
 * their own, so userspace still gets an fd it can mmap() and the audio front
 * end still gets a physical address.
 */
struct mmap_buf {
	struct page *page;
	size_t size;
	struct dma_buf *dmabuf;
};

static struct mmap_buf *dl_buf;
static struct mmap_buf *ul_buf;

static unsigned long dl_phy_addr;
static unsigned long ul_phy_addr;

static void *dl_vir_addr;
static void *ul_vir_addr;

static size_t dl_size;
static size_t ul_size;

static int dl_fd;
static int ul_fd;

static struct sg_table *mmap_buf_map(struct dma_buf_attachment *att,
				     enum dma_data_direction dir)
{
	struct mmap_buf *b = att->dmabuf->priv;
	struct sg_table *sgt;

	sgt = kzalloc(sizeof(*sgt), GFP_KERNEL);
	if (!sgt)
		return ERR_PTR(-ENOMEM);
	if (sg_alloc_table(sgt, 1, GFP_KERNEL)) {
		kfree(sgt);
		return ERR_PTR(-ENOMEM);
	}
	sg_set_page(sgt->sgl, b->page, b->size, 0);
	if (dma_map_sgtable(att->dev, sgt, dir, DMA_ATTR_SKIP_CPU_SYNC)) {
		sg_free_table(sgt);
		kfree(sgt);
		return ERR_PTR(-ENOMEM);
	}
	return sgt;
}

static void mmap_buf_unmap(struct dma_buf_attachment *att,
			   struct sg_table *sgt, enum dma_data_direction dir)
{
	dma_unmap_sgtable(att->dev, sgt, dir, DMA_ATTR_SKIP_CPU_SYNC);
	sg_free_table(sgt);
	kfree(sgt);
}

static int mmap_buf_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma)
{
	struct mmap_buf *b = dmabuf->priv;
	unsigned long len = vma->vm_end - vma->vm_start;

	if (len > PAGE_ALIGN(b->size))
		return -EINVAL;
	return remap_pfn_range(vma, vma->vm_start, page_to_pfn(b->page),
			       len, vma->vm_page_prot);
}

static void mmap_buf_release(struct dma_buf *dmabuf)
{
	struct mmap_buf *b = dmabuf->priv;

	__free_pages(b->page, get_order(b->size));
	kfree(b);
}

static const struct dma_buf_ops mmap_buf_ops = {
	.map_dma_buf = mmap_buf_map,
	.unmap_dma_buf = mmap_buf_unmap,
	.mmap = mmap_buf_mmap,
	.release = mmap_buf_release,
};

static void mtk_free_mmap_buffer(struct mmap_buf **buf, int *fd,
				 unsigned long *phy_addr, void **vir_addr,
				 size_t *size)
{
	/* the exporter frees the pages when the last reference goes */
	if (*buf && (*buf)->dmabuf)
		dma_buf_put((*buf)->dmabuf);

	*buf = NULL;
	*vir_addr = NULL;
	*fd = 0;
	*phy_addr = 0;
	*size = 0;
}

static int mtk_alloc_mmap_buffer(struct mmap_buf **buf, int *fd,
				 unsigned long *phy_addr, void **vir_addr,
				 size_t *size)
{
	DEFINE_DMA_BUF_EXPORT_INFO(exp);
	struct mmap_buf *b;

	b = kzalloc(sizeof(*b), GFP_KERNEL);
	if (!b)
		return -1;

	b->size = MMAP_BUFFER_SIZE;
	b->page = alloc_pages(GFP_KERNEL | __GFP_ZERO | __GFP_DMA32,
			      get_order(b->size));
	if (!b->page) {
		kfree(b);
		return -1;
	}

	exp.ops = &mmap_buf_ops;
	exp.size = PAGE_ALIGN(b->size);
	exp.flags = O_RDWR;
	exp.priv = b;
	b->dmabuf = dma_buf_export(&exp);
	if (IS_ERR(b->dmabuf)) {
		__free_pages(b->page, get_order(b->size));
		kfree(b);
		return -1;
	}

	*fd = dma_buf_fd(b->dmabuf, O_CLOEXEC);
	if (*fd < 0) {
		dma_buf_put(b->dmabuf);	/* frees b */
		*fd = 0;
		return -1;
	}

	*buf = b;
	*phy_addr = page_to_phys(b->page);
	*vir_addr = page_address(b->page);
	*size = b->size;
	return 0;
}

int mtk_get_ion_buffer(void)
{
	pr_debug("+%s()\n", __func__);

	/* drop the buffers of a previous call */
	mtk_free_mmap_buffer(&dl_buf, &dl_fd, &dl_phy_addr, &dl_vir_addr,
			     &dl_size);
	mtk_free_mmap_buffer(&ul_buf, &ul_fd, &ul_phy_addr, &ul_vir_addr,
			     &ul_size);

	if (mtk_alloc_mmap_buffer(&dl_buf, &dl_fd, &dl_phy_addr, &dl_vir_addr,
				  &dl_size))
		return -1;

	if (mtk_alloc_mmap_buffer(&ul_buf, &ul_fd, &ul_phy_addr, &ul_vir_addr,
				  &ul_size)) {
		mtk_free_mmap_buffer(&dl_buf, &dl_fd, &dl_phy_addr,
				     &dl_vir_addr, &dl_size);
		return -1;
	}

	pr_debug("-%s()\n", __func__);
	return 0;
}


int mtk_get_mmap_dl_fd(void)
{
	return dl_fd;
}


int mtk_get_mmap_ul_fd(void)
{
	return ul_fd;
}


void mtk_get_mmap_dl_buffer(unsigned long *phy_addr, void **vir_addr)
{
	*phy_addr = dl_phy_addr;
	*vir_addr = dl_vir_addr;
}


void mtk_get_mmap_ul_buffer(unsigned long *phy_addr, void **vir_addr)
{
	*phy_addr = ul_phy_addr;
	*vir_addr = ul_vir_addr;
}


MODULE_DESCRIPTION("Mediatek Smart Phone PCM Operation");
MODULE_AUTHOR("Kai Chieh Chuang <kaichieh.chuang@mediatek.com>");
MODULE_LICENSE("GPL v2");
MODULE_IMPORT_NS("DMA_BUF");
