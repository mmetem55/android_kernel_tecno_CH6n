// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion iomanager: /proc/iomanager/activity
 * User space (the Transsion IO manager service) writes the name of the
 * current foreground activity (max 127 chars); reading returns it back, or
 * "default" if nothing sensible (<3 chars) was written.
 */
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/string.h>

#define TRAN_IOMGR_ACT_LEN	0x80

static struct proc_dir_entry *tran_iomanager_dir;
static char tran_iomanager_activity[TRAN_IOMGR_ACT_LEN];

const char *tran_iomanager_get_activity(void)
{
	return tran_iomanager_activity;
}
EXPORT_SYMBOL(tran_iomanager_get_activity);

static ssize_t tran_iomanager_activity_write(struct file *file,
					     const char __user *ubuf,
					     size_t count, loff_t *ppos)
{
	if (!count)
		return -1;
	if (count > TRAN_IOMGR_ACT_LEN - 1)
		count = TRAN_IOMGR_ACT_LEN;
	memset(tran_iomanager_activity, 0, sizeof(tran_iomanager_activity));
	if (copy_from_user(tran_iomanager_activity, ubuf, count))
		return count;
	return count;
}

static int tran_iomanager_activity_show(struct seq_file *m, void *v)
{
	if (strlen(tran_iomanager_activity) < 3)
		seq_puts(m, "default\n");
	else
		seq_printf(m, "%s", tran_iomanager_activity);
	return 0;
}

static int tran_iomanager_activity_open(struct inode *inode, struct file *file)
{
	return single_open(file, tran_iomanager_activity_show, pde_data(inode));
}

static const struct proc_ops tran_iomanager_activity_fops = {
	.proc_open	= tran_iomanager_activity_open,
	.proc_read	= seq_read,
	.proc_write	= tran_iomanager_activity_write,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int __init tran_iomanager_init(void)
{
	if (!tran_iomanager_dir) {
		tran_iomanager_dir = proc_mkdir("iomanager", NULL);
		if (!proc_create("activity", 0644, tran_iomanager_dir,
				 &tran_iomanager_activity_fops))
			pr_err("[iomanager} %s: failed to initialize procfs",
			       "tran_iomanager_init_procfs");
	}
	return 0;
}
static void __exit tran_iomanager_exit(void)
{
	remove_proc_entry("activity", tran_iomanager_dir);
	remove_proc_entry("iomanager", NULL);
}

module_init(tran_iomanager_init);
module_exit(tran_iomanager_exit);
MODULE_DESCRIPTION("Transsion iomanager activity node");
MODULE_LICENSE("GPL");
