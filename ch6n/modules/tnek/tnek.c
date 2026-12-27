// SPDX-License-Identifier: GPL-2.0
/*
 * TNEK: Transsion native event kernel channel (/dev/tnek).
 *
 * Reconstructed from the ch6n 4.14.186 vendor Image (tnek_* at
 * ffffff80085a8804..ffffff800941c178). Userspace writes a 1000 byte record
 * {tag[32], type(u64), pid(i32), msg[256]}; the kernel queues it (max 10
 * entries, oldest dropped) and wakes readers, which read the same record back.
 */
#undef pr_fmt
#define pr_fmt(fmt) "tnek: " fmt

#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/list.h>
#include <linux/miscdevice.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#define TNEK_REC_SIZE   1000
#define TNEK_TAG_LEN    30
#define TNEK_MSG_LEN    256
#define TNEK_MAX_QUEUE  10

/* queue node: list head followed by the record that is copied to/from user */
struct tnek_node {
	struct list_head list;
	char tag[0x20];          /* user offset 0x00 (node + 0x10) */
	long long type;          /* user offset 0x20 */
	int pid;                 /* user offset 0x28 */
	char msg[TNEK_MSG_LEN];  /* user offset 0x2c */
};

static LIST_HEAD(tnek_list);
static int tnek_list_len;
static DEFINE_SPINLOCK(tnek_lock);
static DECLARE_WAIT_QUEUE_HEAD(tne_pollwait);
static DECLARE_WAIT_QUEUE_HEAD(tne_readwait);
static int tne_readable;

static void tnek_wake_up_poll_and_read(void)
{
	tne_readable = 1;
	wake_up_interruptible_all(&tne_pollwait);
	wake_up_interruptible_all(&tne_readwait);
}

static struct tnek_node *tnek_get_node_from_list(void)
{
	struct tnek_node *n = NULL;
	unsigned long flags;

	spin_lock_irqsave(&tnek_lock, flags);
	if (tnek_list_len > 0 && !list_empty(&tnek_list)) {
		n = list_first_entry(&tnek_list, struct tnek_node, list);
		list_del(&n->list);
		tnek_list_len--;
	}
	spin_unlock_irqrestore(&tnek_lock, flags);
	return n;
}

static int tnek_get_tne_queue_len(void)
{
	unsigned long flags;
	int len;

	spin_lock_irqsave(&tnek_lock, flags);
	len = tnek_list_len;
	spin_unlock_irqrestore(&tnek_lock, flags);
	return len;
}

static struct tnek_node *tnek_create_node(const char *tag, long long type,
					  int pid, const char *msg)
{
	struct tnek_node *n = kzalloc(sizeof(*n), GFP_ATOMIC);

	if (!n) {
		pr_err("%s, kzalloc fail,return.", __func__);
		return NULL;
	}
	n->type = type;
	n->pid = pid;
	strscpy(n->tag, tag ? tag : "K_Unknown", TNEK_TAG_LEN);
	if (msg)
		strscpy(n->msg, msg, TNEK_MSG_LEN);
	pr_info("%s, type:%lld, tag:%s.\n", __func__, n->type, n->tag);
	return n;
}

/* exported entry point for in-kernel producers */
#include "tnek.h"
void tnek_caller_api(const char *tag, long long type, int pid, const char *msg)
{
	struct tnek_node *n, *old = NULL;
	unsigned long flags;

	n = tnek_create_node(tag, type, pid, msg);
	if (!n)
		return;

	spin_lock_irqsave(&tnek_lock, flags);
	if (tnek_list_len >= TNEK_MAX_QUEUE - 1) {
		pr_info("%s ,Current list is longer than %d, native tne may be blocked!!! skip first.\n",
			"tnek_queue_request", TNEK_MAX_QUEUE);
		if (!list_empty(&tnek_list)) {
			old = list_first_entry(&tnek_list, struct tnek_node, list);
			list_del(&old->list);
			tnek_list_len--;
		}
	}
	if (tnek_list_len < TNEK_MAX_QUEUE - 1 || old) {
		list_add_tail(&n->list, &tnek_list);
		tnek_list_len++;
	}
	spin_unlock_irqrestore(&tnek_lock, flags);

	kfree(old);
	tnek_wake_up_poll_and_read();
}
EXPORT_SYMBOL(tnek_caller_api);

static ssize_t tnek_read(struct file *file, char __user *buf, size_t count,
			 loff_t *ppos)
{
	struct tnek_node *n;
	int ret;

	if (count < TNEK_REC_SIZE) {
		pr_err("%s, readbuf is too small,just quit.\n", "tnek_read");
		return -ENOMEM;
	}

	n = tnek_get_node_from_list();
	if (file->f_flags & O_NONBLOCK) {
		if (!n)
			return -EAGAIN;
	} else {
		while (!n) {
			ret = wait_event_interruptible(tne_readwait,
						       tne_readable == 1);
			if (ret)
				return -ERESTARTSYS;
			tne_readable = 0;
			n = tnek_get_node_from_list();
		}
	}

	ret = copy_to_user(buf, n->tag, TNEK_REC_SIZE);
	pr_info("%s, tag=%s, type=%lld, pid=%d, ret=%d\n", "tnek_read",
		n->tag, n->type, n->pid, TNEK_REC_SIZE);
	kfree(n);
	if (ret) {
		pr_err("%s, copy_to_user return %d.\n", "tnek_read", ret);
		return -ENOMEM;
	}
	return TNEK_REC_SIZE;
}

static ssize_t tnek_write(struct file *file, const char __user *buf,
			  size_t count, loff_t *ppos)
{
	char *rec;
	int not_copied;

	rec = kzalloc(TNEK_REC_SIZE, GFP_KERNEL);
	if (!rec)
		return -ENOMEM;

	/* the vendor build copies 'count' bytes into the fixed 1000 byte buffer */
	if (count > TNEK_REC_SIZE)
		count = TNEK_REC_SIZE;
	not_copied = copy_from_user(rec, buf, count);
	if (not_copied) {
		memset(rec + (count - not_copied), 0, not_copied);
		kfree(rec);
		return -EFAULT;
	}
	pr_info("tnek_write:tag=%s,api->pid=%d\n", rec, *(int *)(rec + 0x28));
	tnek_caller_api(rec, *(long long *)(rec + 0x20), *(int *)(rec + 0x28),
			rec + 0x2c);
	kfree(rec);
	return 0;
}

static __poll_t tnek_poll(struct file *file, poll_table *wait)
{
	if (tnek_get_tne_queue_len() > 0)
		return POLLIN | POLLRDNORM;
	poll_wait(file, &tne_pollwait, wait);
	return 0;
}

static long tnek_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
	return 0;
}

static int tnek_open(struct inode *i, struct file *f)
{
	return 0;
}

static int tnek_release(struct inode *i, struct file *f)
{
	return 0;
}

static const struct file_operations tnek_fops = {
	.owner = THIS_MODULE,
	.read = tnek_read,
	.write = tnek_write,
	.poll = tnek_poll,
	.unlocked_ioctl = tnek_ioctl,
	.open = tnek_open,
	.release = tnek_release,
};

static struct miscdevice tnek_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "tnek",
	.fops = &tnek_fops,
};

static int __init tnek_init(void)
{
	int ret = misc_register(&tnek_misc);

	if (ret)
		pr_info("misc_register failed!\n");
	else
		pr_info("misc_register success!\n");
	return ret;
}

static void __exit tnek_exit(void)
{
	misc_deregister(&tnek_misc);
}

module_init(tnek_init);
module_exit(tnek_exit);

MODULE_DESCRIPTION("Transsion TNEK event channel (reconstructed for CH6n)");
MODULE_LICENSE("GPL v2");
