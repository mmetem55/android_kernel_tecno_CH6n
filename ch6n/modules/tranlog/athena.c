// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion athena: /dev/tranlog_ctl (misc minor 0xfc)
 *
 * Keeps a hash table of thread ids that user space (the Transsion "athena"
 * service) enabled for tracing, plus one global "user experience" flag.
 * ioctl magic 'F':
 *   _IOW('F', 1, 16)  {tid, state}   set one tid
 *   _IOW('F', 2, 4)   {n, tid[n]}    replace the whole set
 *   _IO ('F', 3)                     clear all states
 *   _IOWR('F', 4, 16) {tid, out}     out = tid enabled && user_exp
 *   _IO ('F', 5)                     dump table to the log
 *   _IOW('F', 6, 4)   int            set user_exp flag
 * Every change triggers the athena notifier chain.
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/hash.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/uaccess.h>
#include <linux/ioctl.h>
#include "tranlog.h"

#define ATHENA_HASH_BITS	9

#define ATHENA_SET_TID		_IOW('F', 1, long long[2])
#define ATHENA_SET_TIDS		_IOW('F', 2, int)
#define ATHENA_CLEAR		_IO('F', 3)
#define ATHENA_GET_TID		_IOWR('F', 4, long long[2])
#define ATHENA_DUMP		_IO('F', 5)
#define ATHENA_SET_USEREXP	_IOW('F', 6, int)

struct athena_tid {
	struct athena_tid *next;
	struct athena_tid **pprev;
	long long tid;
	int state;
};

struct athena_dev {
	struct miscdevice misc;
	wait_queue_head_t wq;
	struct mutex mutex;
	int user_exp;
};

static struct athena_dev *athena;
static struct athena_tid *tid_hash[1 << ATHENA_HASH_BITS];
static BLOCKING_NOTIFIER_HEAD(athena_chain);

int register_athena_notifier(struct notifier_block *nb)
{
	return blocking_notifier_chain_register(&athena_chain, nb);
}
EXPORT_SYMBOL(register_athena_notifier);

int unregister_athena_notifier(struct notifier_block *nb)
{
	return blocking_notifier_chain_unregister(&athena_chain, nb);
}
EXPORT_SYMBOL(unregister_athena_notifier);

static struct athena_tid *tid_find(long long tid)
{
	struct athena_tid *t;

	for (t = tid_hash[hash_long(tid, ATHENA_HASH_BITS)]; t; t = t->next)
		if (t->tid == tid)
			return t;
	return NULL;
}

static void tid_set(long long tid, int state)
{
	struct athena_tid *t, **head;

	if (tid <= 0)
		return;
	t = tid_find(tid);
	if (t) {
		t->state = state;
		return;
	}
	t = kzalloc(sizeof(*t), GFP_KERNEL);
	if (!t) {
		pr_err("[athena]alloc tid_state error\n");
		return;
	}
	head = &tid_hash[hash_long(tid, ATHENA_HASH_BITS)];
	t->tid = tid;
	t->state = state;
	t->next = *head;
	if (*head)
		(*head)->pprev = &t->next;
	*head = t;
	t->pprev = head;
}

static void tid_clear_all(void)
{
	struct athena_tid *t;
	int i;

	pr_err("[athena]%s\n", "clear_tid_state");
	for (i = 0; i < (1 << ATHENA_HASH_BITS); i++)
		for (t = tid_hash[i]; t; t = t->next)
			t->state = 0;
}

bool is_tid_enable(long tid)
{
	bool ret = false;
	struct athena_tid *t;

	if (!athena)
		return false;
	mutex_lock(&athena->mutex);
	t = tid_find(tid);
	if (t && t->state)
		ret = athena->user_exp != 0;
	mutex_unlock(&athena->mutex);
	return ret;
}
EXPORT_SYMBOL(is_tid_enable);

static long athena_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct athena_dev *dev = file->private_data;
	void __user *uarg = (void __user *)arg;
	long long v[2] = {};
	long long *tids;
	long long n;
	int i;

	if (!dev)
		return -ENOENT;
	if (_IOC_TYPE(cmd) != 'F')
		return -EINVAL;

	switch (cmd) {
	case ATHENA_GET_TID:
		mutex_lock(&dev->mutex);
		if (copy_from_user(v, uarg, sizeof(v))) {
			pr_err("[athena]%s:copy from user failed\n", "athena_ioctl");
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		mutex_unlock(&dev->mutex);
		pr_err("[athena]get tid:%lld\n", v[0]);
		v[1] = is_tid_enable(v[0]);
		if (copy_to_user(uarg, v, sizeof(v))) {
			pr_err("[athena]%s:copy to user failed\n", "athena_ioctl");
			return -EFAULT;
		}
		return 0;

	case ATHENA_DUMP:
		pr_err("[athena]tid notify\n");
		blocking_notifier_call_chain(&athena_chain, 0, NULL);
		pr_err("[athena]\ndump start\n");
		for (i = 0; i < (1 << ATHENA_HASH_BITS); i++) {
			struct athena_tid *t;

			for (t = tid_hash[i]; t; t = t->next)
				pr_err("[athena]tid:%lld -> %d\n", t->tid, t->state);
		}
		pr_err("[athena]dump end\n");
		return 0;

	case ATHENA_CLEAR:
		mutex_lock(&dev->mutex);
		tid_clear_all();
		mutex_unlock(&dev->mutex);
		break;

	case ATHENA_SET_TIDS:
		mutex_lock(&dev->mutex);
		if (get_user(n, (long long __user *)uarg)) {
			pr_err("[athena]get the size error\n");
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		if (n == 0) {
			mutex_unlock(&dev->mutex);
			mutex_lock(&dev->mutex);
			tid_clear_all();
			mutex_unlock(&dev->mutex);
			return 0;
		}
		tids = kmalloc_array(n + 1, sizeof(long long), GFP_KERNEL);
		if (!tids) {
			pr_err("[athena]alloc tids error\n");
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		if (copy_from_user(tids, uarg, (n + 1) * sizeof(long long))) {
			pr_err("[athena]copy_from_user tids error\n");
			kfree(tids);
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		tid_clear_all();
		for (i = 1; i <= n; i++)
			if (tids[i] > 0)
				tid_set(tids[i], 1);
		kfree(tids);
		mutex_unlock(&dev->mutex);
		break;

	case ATHENA_SET_TID:
		mutex_lock(&dev->mutex);
		if (copy_from_user(v, uarg, sizeof(v))) {
			pr_err("[athena]%s:copy from user failed\n", "athena_ioctl");
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		tid_set(v[0], (int)v[1]);
		mutex_unlock(&dev->mutex);
		break;

	case ATHENA_SET_USEREXP:
		mutex_lock(&dev->mutex);
		if (get_user(i, (int __user *)uarg)) {
			dev->user_exp = 0;
			pr_err("[athena]get the user exp error\n");
			mutex_unlock(&dev->mutex);
			return -EFAULT;
		}
		dev->user_exp = i;
		mutex_unlock(&dev->mutex);
		pr_err("[athena]set user exp:%d\n", i);
		break;

	default:
		return 0;
	}
	blocking_notifier_call_chain(&athena_chain, 0, NULL);
	return 0;
}

static ssize_t athena_ctl_write(struct file *f, const char __user *b, size_t n, loff_t *o)
{
	return n;
}

static int athena_ctl_open(struct inode *inode, struct file *file)
{
	if (!athena)
		return -1;
	if (!file->private_data)
		file->private_data = athena;
	return 0;
}

static int athena_ctl_release(struct inode *inode, struct file *file)
{
	return 0;
}

static const struct file_operations athena_fops = {
	.owner		= THIS_MODULE,
	.write		= athena_ctl_write,
	.unlocked_ioctl	= athena_ioctl,
	.open		= athena_ctl_open,
	.release	= athena_ctl_release,
};

int athena_ctl_init(void)
{
	athena = kzalloc(sizeof(*athena), GFP_KERNEL);
	if (!athena) {
		pr_err("[athena]%s: failed\n", "create_device");
		return -ENOMEM;
	}
	athena->misc.fops = &athena_fops;
	athena->misc.minor = 0xfc;
	athena->misc.name = kstrdup("tranlog_ctl", GFP_KERNEL);
	if (!athena->misc.name || misc_register(&athena->misc)) {
		pr_err("[athena]%s:register misc device failed", "create_device");
		kfree(athena->misc.name);
		kfree(athena);
		athena = NULL;
		return -ENODEV;
	}
	init_waitqueue_head(&athena->wq);
	mutex_init(&athena->mutex);
	return 0;
}

void athena_ctl_exit(void)
{
	if (athena) {
		misc_deregister(&athena->misc);
		athena = NULL;
	}
}
