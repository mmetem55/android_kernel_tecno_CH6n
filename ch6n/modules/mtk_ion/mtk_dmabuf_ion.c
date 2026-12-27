// SPDX-License-Identifier: GPL-2.0
/*
 * /dev/mdb: the MediaTek multimedia extensions of dma-buf.
 *
 * There is no ION in this kernel any more. Buffers are plain dma-bufs with
 * their own exporter, allocated from /dev/dma_heap/{mtk_mm,mtk_mm-uncached,
 * mtk_contig,system,system-uncached}. What the vendor userspace used to do
 * through ION_IOC_CUSTOM on a buffer handle (configure a buffer for an M4U
 * port, get its IOVA, cache maintenance, debug names) is done here on the
 * dma-buf file descriptor: the "handle" of the old command structures is the
 * dma-buf fd. The ioctl number and the structure layouts are unchanged, so
 * libion_mtk.so works without patching; the userspace libion shim maps the
 * legacy alloc/share/import/free calls to dma-heap and dup()/close().
 *
 * Kinds, selected by the heap:
 *   MM      scattered pages, mapped into the M4U on demand
 *   SYSTEM  scattered pages
 *   CONTIG  physically contiguous below 4 GiB
 */
#include <linux/atomic.h>
#include <linux/compat.h>
#include <linux/dma-buf.h>
#include <linux/dma-direct.h>
#include <linux/dma-heap.h>
#include <linux/dma-mapping.h>
#include <linux/fcntl.h>
#include <linux/file.h>
#include <linux/fdtable.h>
#include <linux/idr.h>
#include <linux/iosys-map.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#include "ion.h"
#include "compat_ion.h"
#include "mtk/ion_drv.h"
#include "m4u.h"
#include "m4u_v2_ext.h"

/*
 * The 32-bit callers come in through compat_ion.c, which hands this file kernel scratch copies of the converted
 * structs: from here on copy_from_user()/copy_to_user() accept them (see compat-kuser.h).
 */
#define CH6N_KUSER_SHARED
#include <ch6n/compat-kuser.h>

#define MDB_HEAP_SYSTEM		BIT(0)
#define MDB_HEAP_CONTIG		BIT(1)
#define MDB_HEAP_MM		(BIT(10) | BIT(12))
#define MDB_HEAPS_ALL		(MDB_HEAP_SYSTEM | MDB_HEAP_CONTIG | MDB_HEAP_MM)

#define MDB_NAME_LEN		48
#define MDB_MAX_ORDER		4

enum mdb_kind { MDB_SYSTEM, MDB_CONTIG, MDB_MM };

struct mdb_buf {
	struct dma_buf *dmabuf;	/* NULL for the proxy of a foreign dma-buf */
	size_t size;
	unsigned long npages;
	struct page **pages;
	enum mdb_kind kind;
	bool cached;
	bool foreign;

	/* CPU view, mapped for the ion device so cache maintenance can use
	 * the DMA API.
	 */
	struct sg_table cpu_sgt;
	/* what m4u_alloc_mva_sg() consumes (sg_dma_address = physical) */
	struct sg_table *m4u_sgt;
	bool m4u_sgt_own;

	struct mutex lock;
	void *vaddr;
	int vmap_cnt;

	/* multimedia configuration and IOVA state */
	int module_id;
	int fix_module_id;
	unsigned int security;
	unsigned int coherent;
	unsigned int iova_start;
	unsigned int iova_end;
	unsigned int mva;
	unsigned int fixed_mva;
	int port;
	int fixed_port;
	char dbg_name[MDB_NAME_LEN];
	unsigned int dbg_value[4];

	/* foreign proxy only */
	struct list_head node;
	struct dma_buf *fdb;
	struct dma_buf_attachment *att;
	struct sg_table *att_sgt;
};

struct mdb_client {
	struct mutex lock;
	struct list_head proxies;	/* foreign dma-bufs seen by this open */
	char name[MDB_NAME_LEN];
};

static struct miscdevice mdb_misc;
static atomic_long_t mdb_total;
static const struct dma_buf_ops mdb_ops;

static inline struct device *mdb_device(void)
{
	return mdb_misc.this_device;
}

/* ------------------------------------------------------------------ */
/* M4U (IOVA) handling                                                  */
/* ------------------------------------------------------------------ */

static void mdb_free_mva(struct mdb_buf *b)
{
	if (!b->m4u_sgt)
		return;
	if (b->mva)
		m4u_dealloc_mva_sg(b->port, b->m4u_sgt, b->size, b->mva);
	if (b->fixed_mva)
		m4u_dealloc_mva_sg(b->fixed_port, b->m4u_sgt, b->size,
				   b->fixed_mva);
	b->mva = 0;
	b->fixed_mva = 0;
}

/* looks up (and creates on the first call) the IOVA of the buffer;
 * b->lock held. Mirrors the semantics of the old ION multimedia heap:
 * one normal and one fixed mapping per buffer, the module id must be
 * configured before each call and is consumed by it.
 */
static int mdb_iova_locked(struct mdb_buf *b, bool fixed, u64 *addr,
			   unsigned long *len)
{
	struct port_mva_info_t pi;
	int ret;

	if (b->module_id == -1 && b->fix_module_id == -1) {
		pr_debug("ion: buffer %p not configured\n", b);
		return -EDOM;
	}

	memset(&pi, 0, sizeof(pi));
	pi.cache_coherent = b->coherent;
	pi.security = b->security;
	pi.buf_size = b->size;

	if (fixed) {
		pi.flags = M4U_FLAGS_FIX_MVA;
		pi.emoduleid = b->fix_module_id;
		pi.iova_start = b->iova_start;
		pi.iova_end = b->iova_end;
		if (pi.iova_start == pi.iova_end)
			pi.mva = pi.iova_start;
	} else {
		pi.emoduleid = b->module_id;
	}

	if ((!fixed && !b->mva) || (fixed && !b->fixed_mva)) {
		ret = m4u_alloc_mva_sg(&pi, b->m4u_sgt);
		if (ret < 0) {
			pr_err("mtk_dmabuf: iova map failed port %d ret %d size %zu\n",
			       pi.emoduleid, ret, b->size);
			*addr = 0;
			ret = ret == -ERANGE ? -EDOM : ret;
			goto out;
		}
		if (fixed) {
			b->fixed_mva = pi.mva;
			b->fixed_port = pi.emoduleid;
		} else {
			b->mva = pi.mva;
			b->port = pi.emoduleid;
		}
	}
	*addr = fixed ? b->fixed_mva : b->mva;
	*len = b->size;
	ret = 0;
out:
	if (fixed)
		b->fix_module_id = -1;
	else
		b->module_id = -1;
	return ret;
}

/* ------------------------------------------------------------------ */
/* cache maintenance                                                    */
/* ------------------------------------------------------------------ */

enum mdb_sync { MDB_CLEAN, MDB_INVALID, MDB_FLUSH };

static void mdb_sync_seg(dma_addr_t a, size_t n, enum mdb_sync t)
{
	struct device *d = mdb_device();

	switch (t) {
	case MDB_CLEAN:
		dma_sync_single_for_device(d, a, n, DMA_TO_DEVICE);
		break;
	case MDB_INVALID:
		dma_sync_single_for_cpu(d, a, n, DMA_FROM_DEVICE);
		break;
	default:
		dma_sync_single_for_device(d, a, n, DMA_BIDIRECTIONAL);
		dma_sync_single_for_cpu(d, a, n, DMA_BIDIRECTIONAL);
		break;
	}
}

static void mdb_sync_range(struct mdb_buf *b, size_t off, size_t len,
			   enum mdb_sync t)
{
	struct scatterlist *sg;
	size_t pos = 0;
	int i;

	if (off >= b->size)
		return;
	if (len > b->size - off)
		len = b->size - off;

	for_each_sgtable_dma_sg(&b->cpu_sgt, sg, i) {
		size_t l = sg_dma_len(sg);
		size_t s, e;

		if (pos + l > off && pos < off + len) {
			s = max(pos, off);
			e = min(pos + l, off + len);
			mdb_sync_seg(sg_dma_address(sg) + (s - pos), e - s, t);
		}
		pos += l;
		if (pos >= off + len)
			break;
	}
}

/* byte offset of a user address inside the dma-buf mapping, or -1 */
static ssize_t mdb_va_offset(struct mdb_buf *b, unsigned long va)
{
	struct vm_area_struct *vma;
	ssize_t off = -1;

	if (!va || !current->mm || !b->dmabuf)
		return -1;
	mmap_read_lock(current->mm);
	vma = find_vma(current->mm, va);
	if (vma && va >= vma->vm_start && vma->vm_file == b->dmabuf->file)
		off = (va - vma->vm_start) + ((size_t)vma->vm_pgoff << PAGE_SHIFT);
	mmap_read_unlock(current->mm);
	return off;
}

/* ------------------------------------------------------------------ */
/* buffer allocation and the dma-buf exporter                           */
/* ------------------------------------------------------------------ */

static void mdb_free_pages(struct mdb_buf *b)
{
	unsigned long i;

	for (i = 0; i < b->npages; i++)
		if (b->pages[i])
			__free_page(b->pages[i]);
}

static int mdb_build_tables(struct mdb_buf *b)
{
	struct scatterlist *sg;
	unsigned long i, runs = 0, start = 0;
	int ret;

	for (i = 0; i < b->npages; i++)
		if (!i || page_to_pfn(b->pages[i]) !=
				page_to_pfn(b->pages[i - 1]) + 1)
			runs++;

	ret = sg_alloc_table(&b->cpu_sgt, runs, GFP_KERNEL);
	if (ret)
		return ret;
	b->m4u_sgt = kzalloc(sizeof(*b->m4u_sgt), GFP_KERNEL);
	if (!b->m4u_sgt) {
		sg_free_table(&b->cpu_sgt);
		return -ENOMEM;
	}
	b->m4u_sgt_own = true;
	ret = sg_alloc_table(b->m4u_sgt, runs, GFP_KERNEL);
	if (ret) {
		kfree(b->m4u_sgt);
		b->m4u_sgt = NULL;
		sg_free_table(&b->cpu_sgt);
		return ret;
	}

	sg = b->cpu_sgt.sgl;
	{
		struct scatterlist *m = b->m4u_sgt->sgl;

		for (i = 1; i <= b->npages; i++) {
			if (i < b->npages &&
			    page_to_pfn(b->pages[i]) ==
				    page_to_pfn(b->pages[i - 1]) + 1)
				continue;
			sg_set_page(sg, b->pages[start],
				    (i - start) << PAGE_SHIFT, 0);
			sg_set_page(m, b->pages[start],
				    (i - start) << PAGE_SHIFT, 0);
			sg_dma_address(m) = page_to_phys(b->pages[start]);
			sg_dma_len(m) = (i - start) << PAGE_SHIFT;
			sg = sg_next(sg);
			m = sg_next(m);
			start = i;
		}
	}

	ret = dma_map_sgtable(mdb_device(), &b->cpu_sgt, DMA_BIDIRECTIONAL, 0);
	if (ret) {
		sg_free_table(b->m4u_sgt);
		kfree(b->m4u_sgt);
		b->m4u_sgt = NULL;
		sg_free_table(&b->cpu_sgt);
		return ret;
	}
	return 0;
}

static struct mdb_buf *mdb_alloc_buf(size_t len, enum mdb_kind kind,
				     unsigned int flags)
{
	const gfp_t base = GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN;
	struct mdb_buf *b;
	unsigned long i, done = 0;
	int ret;

	len = PAGE_ALIGN(len);
	if (!len)
		return ERR_PTR(-EINVAL);

	b = kzalloc(sizeof(*b), GFP_KERNEL);
	if (!b)
		return ERR_PTR(-ENOMEM);
	mutex_init(&b->lock);
	b->size = len;
	b->npages = len >> PAGE_SHIFT;
	b->kind = kind;
	b->cached = flags & ION_FLAG_CACHED;
	b->module_id = -1;
	b->fix_module_id = -1;
	b->port = b->fixed_port = -1;

	b->pages = kvcalloc(b->npages, sizeof(*b->pages), GFP_KERNEL);
	if (!b->pages) {
		ret = -ENOMEM;
		goto err_buf;
	}

	if (kind == MDB_CONTIG) {
		unsigned int order = get_order(len);
		struct page *p = alloc_pages(base | __GFP_DMA32, order);

		if (!p) {
			ret = -ENOMEM;
			goto err_pages;
		}
		split_page(p, order);
		for (i = 0; i < (1UL << order); i++) {
			if (i < b->npages)
				b->pages[i] = p + i;
			else
				__free_page(p + i);
		}
	} else {
		while (done < b->npages) {
			unsigned long rem = b->npages - done;
			unsigned int order = min_t(unsigned int, MDB_MAX_ORDER,
						   ilog2(rem));
			struct page *p = NULL;

			for (;; order--) {
				p = alloc_pages(order ? base | __GFP_NORETRY
						      : base, order);
				if (p || !order)
					break;
			}
			if (!p) {
				ret = -ENOMEM;
				goto err_pages;
			}
			if (order)
				split_page(p, order);
			for (i = 0; i < (1UL << order); i++)
				b->pages[done + i] = p + i;
			done += 1UL << order;
		}
	}

	ret = mdb_build_tables(b);
	if (ret)
		goto err_pages;

	atomic_long_add(b->size, &mdb_total);
	return b;

err_pages:
	mdb_free_pages(b);
	kvfree(b->pages);
err_buf:
	kfree(b);
	return ERR_PTR(ret);
}

static struct dma_buf *mdb_export(struct mdb_buf *b, int fd_flags)
{
	DEFINE_DMA_BUF_EXPORT_INFO(exp);
	struct dma_buf *db;

	exp.ops = &mdb_ops;
	exp.size = b->size;
	exp.flags = fd_flags ? fd_flags : O_RDWR;
	exp.priv = b;
	exp.owner = THIS_MODULE;
	db = dma_buf_export(&exp);
	if (!IS_ERR(db))
		b->dmabuf = db;
	return db;
}

static void mdb_buf_destroy(struct mdb_buf *b)
{
	mdb_free_mva(b);
	if (b->vaddr)
		vunmap(b->vaddr);
	dma_unmap_sgtable(mdb_device(), &b->cpu_sgt, DMA_BIDIRECTIONAL, 0);
	sg_free_table(&b->cpu_sgt);
	sg_free_table(b->m4u_sgt);
	kfree(b->m4u_sgt);
	mdb_free_pages(b);
	kvfree(b->pages);
	atomic_long_sub(b->size, &mdb_total);
	kfree(b);
}

static void mdb_release(struct dma_buf *db)
{
	mdb_buf_destroy(db->priv);
}

/*
 * Like the old ION core, hand every importer the table that was already
 * mapped for the ion device: the devices attached here are behind the M4U
 * (or have no DMA ops of their own), they only need the physical addresses
 * in sg_dma_address(), which m4u_alloc_mva_sg() consumes.
 */
static struct sg_table *mdb_map_dma_buf(struct dma_buf_attachment *a,
					enum dma_data_direction dir)
{
	struct mdb_buf *b = a->dmabuf->priv;

	/*
	 * Every importer gets the one table of the buffer, as ION did: MediaTek importers (mtk_videobuf)
	 * keep using the table after they decide that a buffer is not contiguous.
	 */
	return &b->cpu_sgt;
}

static void mdb_unmap_dma_buf(struct dma_buf_attachment *a,
			      struct sg_table *t, enum dma_data_direction dir)
{
}

static int mdb_begin_cpu_access(struct dma_buf *db, enum dma_data_direction dir)
{
	struct mdb_buf *b = db->priv;

	if (b->cached)
		dma_sync_sgtable_for_cpu(mdb_device(), &b->cpu_sgt, dir);
	return 0;
}

static int mdb_end_cpu_access(struct dma_buf *db, enum dma_data_direction dir)
{
	struct mdb_buf *b = db->priv;

	if (b->cached)
		dma_sync_sgtable_for_device(mdb_device(), &b->cpu_sgt, dir);
	return 0;
}

static int mdb_mmap(struct dma_buf *db, struct vm_area_struct *vma)
{
	struct mdb_buf *b = db->priv;
	unsigned long addr = vma->vm_start;
	unsigned long i, first = vma->vm_pgoff;
	int ret;

	if (first + vma_pages(vma) > b->npages)
		return -EINVAL;
	if (!b->cached)
		vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);
	vm_flags_set(vma, VM_DONTEXPAND);
	for (i = 0; addr < vma->vm_end; i++, addr += PAGE_SIZE) {
		ret = vm_insert_page(vma, addr, b->pages[first + i]);
		if (ret)
			return ret;
	}
	return 0;
}

static int mdb_vmap(struct dma_buf *db, struct iosys_map *map)
{
	struct mdb_buf *b = db->priv;
	int ret = 0;

	mutex_lock(&b->lock);
	if (!b->vaddr) {
		pgprot_t prot = b->cached ? PAGE_KERNEL
					  : pgprot_writecombine(PAGE_KERNEL);

		b->vaddr = vmap(b->pages, b->npages, VM_MAP, prot);
		if (!b->vaddr)
			ret = -ENOMEM;
	}
	if (!ret) {
		b->vmap_cnt++;
		iosys_map_set_vaddr(map, b->vaddr);
	}
	mutex_unlock(&b->lock);
	return ret;
}

static void mdb_vunmap(struct dma_buf *db, struct iosys_map *map)
{
	struct mdb_buf *b = db->priv;

	mutex_lock(&b->lock);
	if (!--b->vmap_cnt) {
		vunmap(b->vaddr);
		b->vaddr = NULL;
	}
	mutex_unlock(&b->lock);
}

static const struct dma_buf_ops mdb_ops = {
	.map_dma_buf = mdb_map_dma_buf,
	.unmap_dma_buf = mdb_unmap_dma_buf,
	.begin_cpu_access = mdb_begin_cpu_access,
	.end_cpu_access = mdb_end_cpu_access,
	.mmap = mdb_mmap,
	.vmap = mdb_vmap,
	.vunmap = mdb_vunmap,
	.release = mdb_release,
};


/* ------------------------------------------------------------------ */
/* dma-buf fd -> buffer                                                 */
/* ------------------------------------------------------------------ */

static void mdb_proxy_free(struct mdb_buf *p)
{
	mdb_free_mva(p);
	if (p->att_sgt)
		dma_buf_unmap_attachment_unlocked(p->att, p->att_sgt,
						  DMA_BIDIRECTIONAL);
	if (p->att)
		dma_buf_detach(p->fdb, p->att);
	dma_buf_put(p->fdb);
	kfree(p);
}

/*
 * Resolves a dma-buf fd. Buffers of this driver carry their state; a buffer
 * of another exporter gets a proxy, kept until the file is closed, that is
 * only good for IOVA mapping. The caller drops *dbp with dma_buf_put().
 * c->lock held.
 */
static struct mdb_buf *mdb_fd_buf(struct mdb_client *c, int fd,
				  struct dma_buf **dbp)
{
	struct dma_buf *db;
	struct mdb_buf *p;
	struct dma_buf_attachment *att;
	struct sg_table *sgt;

	if (fd < 0)
		return ERR_PTR(-EBADF);
	db = dma_buf_get(fd);
	if (IS_ERR(db))
		return ERR_CAST(db);
	*dbp = db;
	if (db->ops == &mdb_ops)
		return db->priv;

	list_for_each_entry(p, &c->proxies, node)
		if (p->fdb == db)
			return p;

	p = kzalloc(sizeof(*p), GFP_KERNEL);
	if (!p)
		goto err_put;
	mutex_init(&p->lock);
	p->foreign = true;
	p->size = db->size;
	p->cached = true;
	p->module_id = p->fix_module_id = -1;
	p->port = p->fixed_port = -1;

	att = dma_buf_attach(db, mdb_device());
	if (IS_ERR(att))
		goto err_free;
	sgt = dma_buf_map_attachment_unlocked(att, DMA_BIDIRECTIONAL);
	if (IS_ERR(sgt)) {
		dma_buf_detach(db, att);
		goto err_free;
	}
	get_dma_buf(db);
	p->fdb = db;
	p->att = att;
	p->att_sgt = sgt;
	p->m4u_sgt = sgt;
	list_add(&p->node, &c->proxies);
	return p;

err_free:
	kfree(p);
err_put:
	dma_buf_put(db);
	return ERR_PTR(-ENOMEM);
}

/* ------------------------------------------------------------------ */
/* ION_IOC_CUSTOM: system commands                                      */
/* ------------------------------------------------------------------ */

static int mdb_cache_sync(struct mdb_buf *b, struct dma_buf *db,
			  struct ion_sys_cache_sync_param *p)
{
	enum mdb_sync t;
	size_t off = 0, len;
	ssize_t o;

	if (b->foreign) {
		dma_buf_begin_cpu_access(db, DMA_BIDIRECTIONAL);
		dma_buf_end_cpu_access(db, DMA_BIDIRECTIONAL);
		return 0;
	}
	if (!b->cached)
		return 0;

	switch (p->sync_type) {
	case ION_CACHE_CLEAN_BY_RANGE:
	case ION_CACHE_CLEAN_BY_RANGE_USE_PA:
	case ION_CACHE_CLEAN_ALL:
		t = MDB_CLEAN;
		break;
	case ION_CACHE_INVALID_BY_RANGE:
	case ION_CACHE_INVALID_BY_RANGE_USE_PA:
	case ION_CACHE_INVALID_ALL:
		t = MDB_INVALID;
		break;
	default:
		t = MDB_FLUSH;
		break;
	}

	len = b->size;
	if (p->sync_type != ION_CACHE_CLEAN_ALL &&
	    p->sync_type != ION_CACHE_INVALID_ALL &&
	    p->sync_type != ION_CACHE_FLUSH_ALL) {
		o = mdb_va_offset(b, (unsigned long)p->va);
		if (o >= 0 && p->size) {
			off = o;
			len = p->size;
		}
	}
	mdb_sync_range(b, off, len, t);
	return 0;
}

static int mdb_dma_op(struct mdb_buf *b, struct ion_dma_param *p)
{
	enum mdb_sync t;
	size_t off = 0, len;
	ssize_t o;

	if (b->foreign || !b->cached)
		return 0;

	switch (p->dma_type) {
	case ION_DMA_MAP_AREA:
	case ION_DMA_MAP_AREA_VA:
		t = p->dma_dir == ION_DMA_FROM_DEVICE ? MDB_INVALID : MDB_CLEAN;
		if (p->dma_dir == ION_DMA_BIDIRECTIONAL)
			t = MDB_FLUSH;
		break;
	case ION_DMA_UNMAP_AREA:
	case ION_DMA_UNMAP_AREA_VA:
		t = p->dma_dir == ION_DMA_TO_DEVICE ? MDB_CLEAN : MDB_INVALID;
		break;
	default:
		t = MDB_FLUSH;
		break;
	}

	len = b->size;
	if (p->dma_type != ION_DMA_CACHE_FLUSH_ALL) {
		o = mdb_va_offset(b, (unsigned long)p->va);
		if (o >= 0 && p->size) {
			off = o;
			len = p->size;
		}
	}
	mdb_sync_range(b, off, len, t);
	return 0;
}

static long mdb_sys_ioctl(struct mdb_client *c, unsigned long arg)
{
	struct ion_sys_data p;
	struct dma_buf *db = NULL;
	struct mdb_buf *b;
	long ret = 0;

	if (copy_from_user(&p, (void __user *)arg, sizeof(p)))
		return -EFAULT;

	mutex_lock(&c->lock);
	switch (p.sys_cmd) {
	case ION_SYS_CACHE_SYNC:
		b = mdb_fd_buf(c, p.cache_sync_param.handle, &db);
		ret = IS_ERR(b) ? PTR_ERR(b) :
		      mdb_cache_sync(b, db, &p.cache_sync_param);
		break;
	case ION_SYS_GET_PHYS:
		b = mdb_fd_buf(c, p.get_phys_param.handle, &db);
		if (IS_ERR(b)) {
			ret = PTR_ERR(b);
		} else if (b->kind == MDB_MM || b->foreign) {
			u64 a = 0;
			unsigned long l = 0;

			mutex_lock(&b->lock);
			ret = mdb_iova_locked(b, false, &a, &l);
			mutex_unlock(&b->lock);
			p.get_phys_param.phy_addr = ret ? 0 : a;
			p.get_phys_param.len = ret ? 0 : l;
		} else if (b->kind == MDB_CONTIG) {
			p.get_phys_param.phy_addr = page_to_phys(b->pages[0]);
			p.get_phys_param.len = b->size;
		} else {
			ret = -ENODEV;
		}
		break;
	case ION_SYS_SET_CLIENT_NAME:
		strscpy(c->name, p.client_name_param.name, sizeof(c->name));
		break;
	case ION_SYS_DMA_OP:
		if (!p.dma_param.handle)
			break;
		b = mdb_fd_buf(c, p.dma_param.handle, &db);
		ret = IS_ERR(b) ? PTR_ERR(b) : mdb_dma_op(b, &p.dma_param);
		break;
	default:
		pr_debug("mtk_dmabuf: unsupported sys cmd %d\n", p.sys_cmd);
		ret = -EFAULT;
		break;
	}
	if (db)
		dma_buf_put(db);
	mutex_unlock(&c->lock);

	if (copy_to_user((void __user *)arg, &p, sizeof(p)))
		return -EFAULT;
	return ret;
}

/* ------------------------------------------------------------------ */
/* ION_IOC_CUSTOM: multimedia commands                                  */
/* ------------------------------------------------------------------ */

static long mdb_mm_ioctl(struct mdb_client *c, unsigned long arg)
{
	struct ion_mm_data p;
	struct dma_buf *db = NULL;
	struct mdb_buf *b;
	long ret = 0;

	if (copy_from_user(&p, (void __user *)arg, sizeof(p)))
		return -EFAULT;

	mutex_lock(&c->lock);
	switch (p.mm_cmd) {
	case ION_MM_CONFIG_BUFFER:
	case ION_MM_CONFIG_BUFFER_EXT: {
		struct ion_mm_config_buffer_param *q = &p.config_buffer_param;

		b = mdb_fd_buf(c, q->handle, &db);
		if (IS_ERR(b)) {
			ret = PTR_ERR(b);
			break;
		}
		mutex_lock(&b->lock);
		b->security = q->security;
		b->coherent = q->coherent;
		if (p.mm_cmd == ION_MM_CONFIG_BUFFER_EXT) {
			b->iova_start = q->reserve_iova_start;
			b->iova_end = q->reserve_iova_end;
			b->fix_module_id = q->module_id;
		} else {
			b->module_id = q->module_id;
		}
		mutex_unlock(&b->lock);
		break;
	}
	case ION_MM_GET_IOVA:
	case ION_MM_GET_IOVA_EXT: {
		struct ion_mm_get_iova_param *q = &p.get_phys_param;
		bool fixed;
		unsigned long l;
		u64 a;

		b = mdb_fd_buf(c, q->handle, &db);
		if (IS_ERR(b)) {
			ret = PTR_ERR(b);
			break;
		}
		if (q->module_id < 0) {
			ret = -EFAULT;
			break;
		}
		fixed = (q->phy_addr & 0xffff) == ION_FLAG_GET_FIXED_PHYS &&
			q->len == ION_FLAG_GET_FIXED_PHYS;

		mutex_lock(&b->lock);
		b->security = q->security;
		b->coherent = q->coherent;
		if (p.mm_cmd == ION_MM_GET_IOVA_EXT) {
			b->iova_start = q->reserve_iova_start;
			b->iova_end = q->reserve_iova_end;
			b->fix_module_id = q->module_id;
		} else {
			b->module_id = q->module_id;
		}
		ret = mdb_iova_locked(b, fixed, &a, &l);
		mutex_unlock(&b->lock);
		if (ret) {
			q->phy_addr = 0;
			q->len = 0;
			ret = -EFAULT;
		} else {
			q->phy_addr = a;
			q->len = l;
		}
		break;
	}
	case ION_MM_SET_DEBUG_INFO:
	case ION_MM_GET_DEBUG_INFO: {
		struct ion_mm_buf_debug_info *q = &p.buf_debug_info_param;

		b = mdb_fd_buf(c, q->handle, &db);
		if (IS_ERR(b)) {
			ret = PTR_ERR(b);
			break;
		}
		mutex_lock(&b->lock);
		if (p.mm_cmd == ION_MM_SET_DEBUG_INFO) {
			strscpy(b->dbg_name, q->dbg_name, sizeof(b->dbg_name));
			b->dbg_value[0] = q->value1;
			b->dbg_value[1] = q->value2;
			b->dbg_value[2] = q->value3;
			b->dbg_value[3] = q->value4;
		} else {
			strscpy(q->dbg_name, b->dbg_name, sizeof(q->dbg_name));
			q->value1 = b->dbg_value[0];
			q->value2 = b->dbg_value[1];
			q->value3 = b->dbg_value[2];
			q->value4 = b->dbg_value[3];
		}
		mutex_unlock(&b->lock);
		break;
	}
	case ION_MM_ACQ_CACHE_POOL:
	case ION_MM_QRY_CACHE_POOL:
		/* there is no page pool any more */
		p.pool_info_param.ret = 0;
		break;
	default:
		pr_debug("mtk_dmabuf: unsupported mm cmd %d\n", p.mm_cmd);
		ret = -EFAULT;
		break;
	}
	if (db && !IS_ERR(db))
		dma_buf_put(db);
	mutex_unlock(&c->lock);

	if (copy_to_user((void __user *)arg, &p, sizeof(p)))
		return -EFAULT;
	return ret;
}

/* ------------------------------------------------------------------ */
/* the device                                                           */
/* ------------------------------------------------------------------ */

static int mdb_pick_kind(unsigned int mask, enum mdb_kind *kind)
{
	if (mask & MDB_HEAP_MM)
		*kind = MDB_MM;
	else if (mask & MDB_HEAP_CONTIG)
		*kind = MDB_CONTIG;
	else if (mask & MDB_HEAP_SYSTEM)
		*kind = MDB_SYSTEM;
	else
		return -ENODEV;
	return 0;
}

/*
 * The legacy ION buffer calls, for vendor code that carries its own copy of
 * the old libion and issues the ioctls itself. A handle is a dma-buf fd, so
 * these are one-liners: alloc = allocate + new fd, share/map/import = a new
 * fd for the same dma-buf, free = close the fd.
 */
static long mdb_legacy_alloc(unsigned long arg)
{
	struct ion_allocation_data a;
	struct dma_buf *db;
	struct mdb_buf *b;
	enum mdb_kind kind;
	int fd, ret;

	if (copy_from_user(&a, (void __user *)arg, sizeof(a)))
		return -EFAULT;
	ret = mdb_pick_kind(a.heap_id_mask, &kind);
	if (ret)
		return ret;
	b = mdb_alloc_buf(a.len, kind, a.flags);
	if (IS_ERR(b))
		return PTR_ERR(b);
	db = mdb_export(b, 0);
	if (IS_ERR(db)) {
		mdb_buf_destroy(b);
		return PTR_ERR(db);
	}
	fd = dma_buf_fd(db, O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(db);
		return fd;
	}
	a.handle = fd;
	if (copy_to_user((void __user *)arg, &a, sizeof(a))) {
		close_fd(fd);
		return -EFAULT;
	}
	return 0;
}

/* import: new fd in dst for the dma-buf in src; share/map the other way */
static long mdb_legacy_dup(unsigned long arg, bool import)
{
	struct ion_fd_data d;
	struct dma_buf *db;
	int fd;

	if (copy_from_user(&d, (void __user *)arg, sizeof(d)))
		return -EFAULT;
	db = dma_buf_get(import ? d.fd : d.handle);
	if (IS_ERR(db))
		return PTR_ERR(db);
	fd = dma_buf_fd(db, O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(db);
		return fd;
	}
	if (import)
		d.handle = fd;
	else
		d.fd = fd;
	if (copy_to_user((void __user *)arg, &d, sizeof(d))) {
		close_fd(fd);
		return -EFAULT;
	}
	return 0;
}

static long mdb_legacy_sync(unsigned long arg)
{
	struct ion_fd_data d;
	struct dma_buf *db;

	if (copy_from_user(&d, (void __user *)arg, sizeof(d)))
		return -EFAULT;
	db = dma_buf_get(d.fd);
	if (IS_ERR(db))
		return PTR_ERR(db);
	dma_buf_end_cpu_access(db, DMA_BIDIRECTIONAL);
	dma_buf_put(db);
	return 0;
}

static long mdb_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct mdb_client *c = filp->private_data;
	struct ion_custom_data data;

	switch (cmd) {
	case ION_IOC_ALLOC:
		return mdb_legacy_alloc(arg);
	case ION_IOC_FREE: {
		struct ion_handle_data h;

		if (copy_from_user(&h, (void __user *)arg, sizeof(h)))
			return -EFAULT;
		return close_fd(h.handle);
	}
	case ION_IOC_MAP:
	case ION_IOC_SHARE:
		return mdb_legacy_dup(arg, false);
	case ION_IOC_IMPORT:
		return mdb_legacy_dup(arg, true);
	case ION_IOC_SYNC:
		return mdb_legacy_sync(arg);
	case ION_IOC_CUSTOM:
		break;
	default:
		return -ENOTTY;
	}
	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	switch (data.cmd) {
	case ION_CMD_SYSTEM:
		return mdb_sys_ioctl(c, data.arg);
	case ION_CMD_MULTIMEDIA:
		return mdb_mm_ioctl(c, data.arg);
	default:
		return -EINVAL;
	}
}

static int mdb_open(struct inode *inode, struct file *filp)
{
	struct mdb_client *c = kzalloc(sizeof(*c), GFP_KERNEL);

	if (!c)
		return -ENOMEM;
	mutex_init(&c->lock);
	INIT_LIST_HEAD(&c->proxies);
	snprintf(c->name, sizeof(c->name), "%.16s-%d", current->comm,
		 current->tgid);
	filp->private_data = c;
	return 0;
}

static int mdb_close(struct inode *inode, struct file *filp)
{
	struct mdb_client *c = filp->private_data;
	struct mdb_buf *p, *n;

	list_for_each_entry_safe(p, n, &c->proxies, node)
		mdb_proxy_free(p);
	kfree(c);
	return 0;
}

static const struct file_operations mdb_fops = {
	.owner = THIS_MODULE,
	.open = mdb_open,
	.release = mdb_close,
	.unlocked_ioctl = mdb_ioctl,
	.compat_ioctl = compat_ion_ioctl,
};

/* ------------------------------------------------------------------ */
/* dma-heap front ends (gralloc allocates through /dev/dma_heap/...)    */
/* ------------------------------------------------------------------ */

struct mdb_dmaheap {
	const char *name;
	enum mdb_kind kind;
	unsigned int flags;
};

static const struct mdb_dmaheap mdb_dmaheaps[] = {
	{ "mtk_mm", MDB_MM, ION_FLAG_CACHED | ION_FLAG_CACHED_NEEDS_SYNC },
	{ "mtk_mm-uncached", MDB_MM, 0 },
	{ "mtk_contig", MDB_CONTIG, ION_FLAG_CACHED | ION_FLAG_CACHED_NEEDS_SYNC },
	{ "system", MDB_SYSTEM, ION_FLAG_CACHED | ION_FLAG_CACHED_NEEDS_SYNC },
	{ "system-uncached", MDB_SYSTEM, 0 },
};

static struct dma_buf *mdb_heap_allocate(struct dma_heap *heap,
					 unsigned long len,
					 u32 fd_flags, u64 heap_flags)
{
	const struct mdb_dmaheap *h = dma_heap_get_drvdata(heap);
	struct mdb_buf *b = mdb_alloc_buf(len, h->kind, h->flags);
	struct dma_buf *db;

	if (IS_ERR(b))
		return ERR_CAST(b);
	db = mdb_export(b, fd_flags);
	if (IS_ERR(db))
		mdb_buf_destroy(b);
	return db;
}

static const struct dma_heap_ops mdb_heap_ops = {
	.allocate = mdb_heap_allocate,
};

static int mdb_dmaheap_init(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(mdb_dmaheaps); i++) {
		struct dma_heap_export_info info = {
			.name = mdb_dmaheaps[i].name,
			.ops = &mdb_heap_ops,
			.priv = (void *)&mdb_dmaheaps[i],
		};
		struct dma_heap *heap = dma_heap_add(&info);

		if (IS_ERR(heap))
			pr_err("mtk_dmabuf: dma heap %s failed %ld\n", info.name,
			       PTR_ERR(heap));
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* module glue                                                          */
/* ------------------------------------------------------------------ */

size_t ion_mm_heap_total_memory(void)
{
	return atomic_long_read(&mdb_total);
}

void ion_mm_heap_memory_detail(void)
{
	pr_info("ion: %ld bytes in dma-buf backed buffers\n",
		atomic_long_read(&mdb_total));
}

int ch6n_mdb_init(void)
{
	int ret;

	mdb_misc.minor = MISC_DYNAMIC_MINOR;
	mdb_misc.name = "mdb";
	mdb_misc.fops = &mdb_fops;
	ret = misc_register(&mdb_misc);
	if (ret) {
		pr_err("mtk_dmabuf: misc_register failed %d\n", ret);
		return ret;
	}
	mdb_misc.this_device->coherent_dma_mask = DMA_BIT_MASK(64);
	mdb_misc.this_device->dma_mask = &mdb_misc.this_device->coherent_dma_mask;
	return mdb_dmaheap_init();
}

void ch6n_mdb_exit(void)
{
	misc_deregister(&mdb_misc);
}

MODULE_IMPORT_NS("DMA_BUF");
MODULE_IMPORT_NS("DMA_BUF_HEAP");
