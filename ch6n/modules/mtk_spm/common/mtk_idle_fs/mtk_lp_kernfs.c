/*
 * Copyright (C) 2018 MediaTek Inc.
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

#include <linux/mutex.h>
#include <linux/slab.h>

#include "mtk_lp_kernfs.h" /* ch6n: was <mtk_lp_kernfs.h> */
#include "mtk_lp_sysfs.h" /* ch6n: was <mtk_lp_sysfs.h> */

#include <linux/sysfs.h>

#define MTK_LP_SYSFS_POWER_BUFFER_SZ	8192

/*
 * kernfs_* is not exported to modules, and the vendor files had to be bigger than PAGE_SIZE: the group
 * "dir" is a child kobject and every attribute becomes a bin_attribute whose read()/write() call the
 * original kobj_attribute show()/store() with an 8 KiB scratch buffer (show() gets the parent kobject,
 * like the kernfs node's parent->priv did).
 */
struct ch6n_lp_file {
	struct bin_attribute battr;
	struct kobject *parent;
	struct kobj_attribute *kattr;
};

static ssize_t ch6n_lp_read(struct file *f, struct kobject *kobj, const struct bin_attribute *ba,
			    char *out, loff_t off, size_t count)
{
	struct ch6n_lp_file *lf = container_of(ba, struct ch6n_lp_file, battr);
	ssize_t n;
	char *buf;

	if (!lf->kattr->show)
		return -EIO;
	buf = kzalloc(MTK_LP_SYSFS_POWER_BUFFER_SZ, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	n = lf->kattr->show(lf->parent, lf->kattr, buf);
	if (n < 0 || off >= n) {
		kfree(buf);
		return n < 0 ? n : 0;
	}
	n = min_t(ssize_t, n - off, count);
	memcpy(out, buf + off, n);
	kfree(buf);
	return n;
}

static ssize_t ch6n_lp_write(struct file *f, struct kobject *kobj, const struct bin_attribute *ba,
			     char *in, loff_t off, size_t count)
{
	struct ch6n_lp_file *lf = container_of(ba, struct ch6n_lp_file, battr);
	char *buf;
	ssize_t r;

	if (!lf->kattr->store || !count)
		return 0;
	buf = kmalloc(count + 1, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	memcpy(buf, in, count);
	buf[count] = '\0';
	r = lf->kattr->store(lf->parent, lf->kattr, buf, count);
	kfree(buf);
	return r;
}

int mtk_lp_kernfs_create_group(struct kobject *kobj, struct attribute_group *grp)
{
	struct kobject *dir;
	struct attribute *const *attr;

	dir = kobject_create_and_add(grp->name, kobj);
	if (!dir)
		return -ENOMEM;
	for (attr = grp->attrs; attr && *attr; attr++) {
		struct ch6n_lp_file *lf = kzalloc(sizeof(*lf), GFP_KERNEL);

		if (!lf)
			return -ENOMEM;
		sysfs_bin_attr_init(&lf->battr);
		lf->battr.attr.name = (*attr)->name;
		lf->battr.attr.mode = (*attr)->mode & 0755;
		lf->battr.size = 0;
		lf->battr.read = ch6n_lp_read;
		lf->battr.write = ch6n_lp_write;
		lf->parent = kobj;
		lf->kattr = container_of(*attr, struct kobj_attribute, attr);
		if (sysfs_create_bin_file(dir, &lf->battr))
			kfree(lf);
	}
	return 0;
}

size_t get_mtk_lp_kernfs_bufsz_max(void)
{
	return MTK_LP_SYSFS_POWER_BUFFER_SZ;
}
