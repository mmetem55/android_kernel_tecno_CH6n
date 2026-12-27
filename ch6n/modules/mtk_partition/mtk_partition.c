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

#include <linux/types.h>
#include <linux/blkdev.h>
#include <linux/fs.h>
#include <linux/string.h>
#include <mt-plat/mtk_boot.h>

/*
 * ch6n: hd_struct/disk_part_iter are gone (5.x); a partition is a struct block_device now.
 * Same contract as before: returns the partition with a device reference held, NULL if missing.
 */
struct block_device *get_part(const char *name)
{
	struct file *f;
	struct gendisk *disk;
	struct block_device *part = NULL, *p;
	unsigned long idx;
	int boot_type;

	if (!name)
		return NULL;

	boot_type = get_boot_type();
	f = bdev_file_open_by_path(boot_type == BOOTDEV_UFS ? "/dev/sdc" : "/dev/mmcblk0",
				   BLK_OPEN_READ, NULL, NULL);
	if (IS_ERR(f))
		return NULL;
	disk = file_bdev(f)->bd_disk;

	if (get_capacity(disk) == 0)
		goto out;

	rcu_read_lock();
	xa_for_each(&disk->part_tbl, idx, p) {
		if (p->bd_meta_info && !strcmp(p->bd_meta_info->volname, name)) {
			get_device(&p->bd_device);
			part = p;
			break;
		}
	}
	rcu_read_unlock();
out:
	fput(f);
	return part;
}
EXPORT_SYMBOL(get_part);

void put_part(struct block_device *part)
{
	if (part)
		put_device(&part->bd_device);
}
EXPORT_SYMBOL(put_part);

#include <linux/module.h>
MODULE_LICENSE("GPL");
