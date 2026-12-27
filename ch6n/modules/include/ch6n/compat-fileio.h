/* SPDX-License-Identifier: GPL-2.0 */
/* 4.14 sys_open/sys_read/... + set_fs() style kernel file I/O on 6.18 (filp_open/kernel_read). */
#ifndef __CH6N_COMPAT_FILEIO_H__
#define __CH6N_COMPAT_FILEIO_H__
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/err.h>

typedef int mm_segment_t;
#define get_fs()	0
#define set_fs(x)	do { (void)(x); } while (0)
#define get_ds()	0
#define KERNEL_DS	0

static inline long ch6n_sys_open(const char *path, int flags, int mode)
{
	struct file *f = filp_open(path, flags, mode);

	return IS_ERR(f) ? PTR_ERR(f) : (long)(uintptr_t)f;
}
static inline long ch6n_sys_lseek(long fd, long off, int whence)
{
	return vfs_llseek((struct file *)(uintptr_t)fd, off, whence);
}
static inline long ch6n_sys_read(long fd, void *buf, size_t n)
{
	struct file *f = (struct file *)(uintptr_t)fd;

	return kernel_read(f, buf, n, &f->f_pos);
}
static inline long ch6n_sys_write(long fd, const void *buf, size_t n)
{
	struct file *f = (struct file *)(uintptr_t)fd;

	return kernel_write(f, buf, n, &f->f_pos);
}
static inline long ch6n_sys_close(long fd)
{
	return filp_close((struct file *)(uintptr_t)fd, NULL);
}
#define sys_open	ch6n_sys_open
#define sys_lseek	ch6n_sys_lseek
#define sys_read	ch6n_sys_read
#define sys_write	ch6n_sys_write
#define sys_close	ch6n_sys_close
#endif
