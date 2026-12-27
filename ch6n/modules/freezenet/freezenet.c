// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion freezenet: helper for the Transsion app freezer.
 *
 * /dev/freezenet (char device "freezenet", class "freezenet")
 *  - ioctl 0: struct freezenet_cmd {act, uid, len}; act:
 *        0 add uid to the (sorted) frozen-uid table
 *        1 remove uid
 *        2 set freeze state byte (u8 follows the header)
 *        3 enable event reporting
 *        4 disable event reporting and flush ring
 *        5 lookup: was the uid seen within the last 5 s (u64 user ptr follows)
 *        100 binder wake-up for uid, 101 binder can-freeze for uid
 *  - ioctl 1: set read timeout (jiffies, max 100)
 *  - read(): returns up to N fixed 12-byte events {type, uid, arg}.
 *        type 2 = fatal signal delivered to a table uid (arg = signal)
 *        type 3 = binder ref count of a table uid went 0<->1 (arg 1 = wake)
 *
 * The signal event comes from register_signal_handle() in kernel/signal.c.
 */
#undef pr_fmt
#define pr_fmt(fmt) "freezenet <E> " fmt
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/cred.h>
#include <linux/uidgid.h>
#include <trace/hooks/signal.h>
#include "freezenet.h"
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/timekeeping.h>


#define FN_MAX_UIDS	64
#define FN_RING_SIZE	128
#define FN_MIN_UID	10000

struct fn_uid_info {		/* 0x20 bytes */
	u32 uid;
	int binder_ref;		/* +4 */
	s64 ts;			/* +8: last lookup time (sec) */
	u32 pad0;		/* +0x10 */
	u8 pad1[8];		/* +0x11 */
	u8 frozen;		/* +0x18 */
	u8 pad2[3];
	u32 pad3;		/* +0x1c */
};

struct fn_uid_table {		/* 0x810 bytes */
	struct fn_uid_info e[FN_MAX_UIDS];
	u32 capacity;		/* +0x800 */
	u32 count;		/* +0x804 */
	rwlock_t lock;		/* +0x808 */
};

struct fn_event {
	u32 type;
	u32 uid;
	u32 arg;
};

struct fn_report_table {	/* 0x630 bytes */
	struct fn_event ev[FN_RING_SIZE];
	u32 rd;			/* +0x600 */
	u32 wr;			/* +0x604 */
	u32 size;		/* +0x608 */
	u32 enabled;		/* +0x60c */
	int timeout;		/* +0x610 */
	spinlock_t lock;	/* +0x614 */
	wait_queue_head_t wq;	/* +0x618 */
};

struct fn_cmd {
	u32 act;
	u32 uid;
	u32 len;
};

static struct fn_uid_table *uid_table;
static struct fn_report_table *report_table;
static dev_t fn_devno;
static struct cdev fn_cdev;
static struct class *fn_class;
static struct device *fn_dev;

/* ------------------------------------------------------------------ */

static int async_send_to_user(const struct fn_event *e)
{
	struct fn_report_table *t = report_table;

	if (!e || !t) {
		pr_err("report_table is null\n");
		return -EINVAL;
	}
	spin_lock_bh(&t->lock);
	if (!t->enabled) {
		spin_unlock_bh(&t->lock);
		return 0;
	}
	t->ev[t->wr] = *e;
	t->wr = (t->wr + 1) % t->size;
	if (t->rd == t->wr)		/* ring full: drop oldest */
		t->rd = (t->wr + 1) % t->size;
	spin_unlock_bh(&t->lock);
	wake_up_interruptible(&t->wq);
	return 0;
}

static void fn_send(u32 type, u32 uid, u32 arg)
{
	struct fn_event e = { type, uid, arg };

	async_send_to_user(&e);
}

/* returns entry with the read lock held, or NULL (lock still held!) */
static struct fn_uid_info *get_uid_info(u32 uid)
{
	int lo = 0, hi;

	read_lock_bh(&uid_table->lock);
	hi = uid_table->count - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		struct fn_uid_info *e = &uid_table->e[mid];

		if (e->uid == uid)
			return e;
		if (e->uid <= uid)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return NULL;
}

static void put_uid_info(void)
{
	read_unlock_bh(&uid_table->lock);
}

void freezed_wakeup_app(u32 uid)
{
	fn_send(2, uid, 0);
}
EXPORT_SYMBOL(freezed_wakeup_app);

int freezed_wakeup_binder(u32 uid)
{
	struct fn_uid_info *e;
	int ret = 0;

	if (uid < FN_MIN_UID)
		return -2;
	e = get_uid_info(uid);
	if (!e) {
		ret = -3;
	} else if (e->binder_ref++ == 0) {
		fn_send(3, uid, 1);
	}
	put_uid_info();
	return ret;
}
EXPORT_SYMBOL(freezed_wakeup_binder);

int freezed_canfreeze_binder(u32 uid)
{
	struct fn_uid_info *e;
	int ret = 0;

	if (uid < FN_MIN_UID)
		return -2;
	e = get_uid_info(uid);
	if (!e) {
		ret = -3;
	} else if (--e->binder_ref == 0) {
		fn_send(3, uid, 0);
	}
	put_uid_info();
	return ret;
}
EXPORT_SYMBOL(freezed_canfreeze_binder);

/* called from __send_signal() for SIGQUIT/SIGABRT/SIGKILL/SIGTERM */
static void signal_callback(u32 uid, int sig)
{
	struct fn_uid_info *e;

	if (uid < FN_MIN_UID)
		return;
	e = get_uid_info(uid);
	if (e && e->frozen) {
		put_uid_info();
		fn_send(2, uid, sig);
		return;
	}
	put_uid_info();
}

/* ------------------------------------------------------------------ */

static int read_report_table(struct fn_report_table *t, char __user *buf,
			     size_t count)
{
	size_t max = count / sizeof(struct fn_event);
	u32 rd, wr, n, first;
	int copied = 0;

	spin_lock_bh(&t->lock);
	rd = t->rd;
	wr = t->wr;
	if (rd == wr) {
		pr_err("not data in ringbuffer\n");
		spin_unlock_bh(&t->lock);
		return -1;
	}
	if (rd < wr) {
		n = min_t(u32, wr - rd, max);
		if (!n)
			goto out;
		if (copy_to_user(buf, &t->ev[rd], n * sizeof(struct fn_event))) {
			copied = -1;
			goto out;
		}
		t->rd = (rd + n) % t->size;
		copied = n * sizeof(struct fn_event);
	} else {
		first = t->size - rd;
		if (max < first) {		/* only part of the tail fits */
			n = max;
			if (n && copy_to_user(buf, &t->ev[rd], n * sizeof(struct fn_event)))
				copied = -1;
			else if (n) {
				t->rd = (rd + n) % t->size;
				copied = n * sizeof(struct fn_event);
			}
			goto out;
		}
		if (first && copy_to_user(buf, &t->ev[rd], first * sizeof(struct fn_event))) {
			copied = -1;
			goto out;
		}
		copied = first * sizeof(struct fn_event);
		t->rd = (rd + first) % t->size;
		n = min(max - first, (size_t)wr);
		if (n) {
			if (copy_to_user(buf + copied, &t->ev[t->rd],
					 n * sizeof(struct fn_event))) {
				goto out;
			}
			copied += n * sizeof(struct fn_event);
			t->rd = (t->rd + n) % t->size;
		}
	}
out:
	spin_unlock_bh(&t->lock);
	return copied;
}

static ssize_t freezenet_read(struct file *file, char __user *buf,
			      size_t count, loff_t *ppos)
{
	struct fn_report_table *t = file->private_data;
	long timeout;
	int ret;

	if (t->rd == t->wr) {
		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		timeout = t->timeout;
		if (timeout <= 0) {
			ret = wait_event_interruptible(t->wq, t->rd != t->wr);
			if (ret)
				return ret;
		} else if (t->rd == t->wr) {
			ret = wait_event_interruptible_timeout(t->wq,
							       t->rd != t->wr,
							       timeout);
			if (ret < 0)
				return ret;
		}
	} else if (t->timeout > 0 && t->rd == t->wr) {
		/* unreachable, kept for symmetry with the original */
	}
	return read_report_table(t, buf, count);
}

static ssize_t freezenet_write(struct file *file, const char __user *buf,
			       size_t count, loff_t *ppos)
{
	return count;
}

static unsigned int freezenet_poll(struct file *file, poll_table *wait)
{
	struct fn_report_table *t = file->private_data;

	poll_wait(file, &t->wq, wait);
	return t->rd != t->wr ? POLLIN | POLLRDNORM : 0;
}

static int uid_table_add(u32 uid, u8 frozen)
{
	struct fn_uid_table *t = uid_table;
	u32 i, n;

	write_lock_bh(&t->lock);
	n = t->count;
	if (n == 0) {
		memset(&t->e[0], 0, sizeof(t->e[0]));
		t->e[0].uid = uid;
		t->count = 1;
		goto done;
	}
	if (n >= t->capacity) {
		pr_err("uid_info_capacity too small\n");
		write_unlock_bh(&t->lock);
		return -ENOMEM;
	}
	for (i = 0; i < n; i++) {
		if (t->e[i].uid == uid) {		/* re-add: reset entry */
			memset(&t->e[i], 0, sizeof(t->e[i]));
			t->e[i].uid = uid;
			goto done;
		}
	}
	for (i = n; i > 0 && t->e[i - 1].uid > uid; i--)
		t->e[i] = t->e[i - 1];
	memset(&t->e[i], 0, sizeof(t->e[i]));
	t->e[i].uid = uid;
	t->count++;
done:
	write_unlock_bh(&t->lock);
	return 0;
}

static int uid_table_del(u32 uid)
{
	struct fn_uid_table *t = uid_table;
	u32 i;
	int ret = -ENOENT;

	write_lock_bh(&t->lock);
	for (i = 0; i < t->count; i++) {
		if (t->e[i].uid != uid)
			continue;
		memmove(&t->e[i], &t->e[i + 1], (t->count - i - 1) * sizeof(t->e[0]));
		t->count--;
		ret = 0;
		break;
	}
	write_unlock_bh(&t->lock);
	return ret;
}

static long freezenet_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct fn_report_table *rt = report_table;
	struct fn_cmd c;
	u8 state;
	int ret = 0;

	if (cmd == 2)
		return 0;
	if (cmd == 1) {
		rt->timeout = arg > 99 ? 100 : (int)arg;
		return 0;
	}
	if (cmd != 0) {
		pr_err("Unknown ioctl cmd\n");
		return 0;
	}

	if (copy_from_user(&c, (void __user *)arg, sizeof(c))) {
		pr_err("Err ioctl cmd_info\n");
		return -EINVAL;
	}

	if (c.act == 4) {		/* stop reporting, flush */
		if (!rt) {
			pr_err("report_table is null\n");
			return -EINVAL;
		}
		spin_lock_bh(&rt->lock);
		rt->enabled = 0;
		rt->timeout = 0;
		rt->rd = rt->wr = 0;
		spin_unlock_bh(&rt->lock);
		return 0;
	}
	if (c.act == 3) {		/* start reporting */
		if (!rt) {
			pr_err("report_table is null\n");
			return -EINVAL;
		}
		spin_lock_bh(&rt->lock);
		rt->enabled = 1;
		spin_unlock_bh(&rt->lock);
		return 0;
	}

	if (c.uid < FN_MIN_UID) {
		pr_err("Err uid %d too small\n", c.uid);
		return -EINVAL;
	}

	switch (c.act) {
	case 0:
		if (c.len > 0x80) {
			pr_err("Err data len %d\n", c.len);
			return -EINVAL;
		}
		return uid_table_add(c.uid, 0);
	case 1:
		return uid_table_del(c.uid);
	case 2: {
		u32 i;

		if (copy_from_user(&state, (u8 __user *)arg + sizeof(c), 1)) {
			pr_err("Err uid freeze_state copy\n");
			return -EINVAL;
		}
		write_lock_bh(&uid_table->lock);
		ret = -1;
		for (i = 0; i < uid_table->count; i++) {
			if (uid_table->e[i].uid == c.uid) {
				uid_table->e[i].frozen = state;
				ret = 0;
				break;
			}
		}
		write_unlock_bh(&uid_table->lock);
		return ret;
	}
	case 5: {
		u64 uptr;
		u32 res = 0, i;
		struct timespec64 ts;

		if (c.len != 8 ||
		    copy_from_user(&uptr, (u8 __user *)arg + sizeof(c), 8)) {
			pr_err("Err copy from user in LOOKUP \n");
			return -EINVAL;
		}
		read_lock_bh(&uid_table->lock);
		for (i = 0; i < uid_table->count; i++) {
			if (uid_table->e[i].uid == c.uid) {
				ktime_get_real_ts64(&ts);
				res = (ts.tv_sec - uid_table->e[i].ts) < 5;
				break;
			}
		}
		read_unlock_bh(&uid_table->lock);
		if (copy_to_user((void __user *)(unsigned long)uptr, &res, 4)) {
			pr_err("Err copy to user in LOOKUP \n");
			return -EINVAL;
		}
		return 0;
	}
	case 100:
		return freezed_wakeup_binder(c.uid);
	case 101:
		return freezed_canfreeze_binder(c.uid);
	default:
		pr_err("Err cmd_info act %d\n", c.act);
		return -EINVAL;
	}
}

static int freezenet_open(struct inode *inode, struct file *file)
{
	file->private_data = report_table;
	return 0;
}

static int freezenet_release(struct inode *inode, struct file *file)
{
	return 0;
}

static const struct file_operations freezenet_fops = {
	.owner		= THIS_MODULE,
	.read		= freezenet_read,
	.write		= freezenet_write,
	.poll		= freezenet_poll,
	.unlocked_ioctl	= freezenet_ioctl,
	.open		= freezenet_open,
	.release	= freezenet_release,
};

static int init_device(void)
{
	uid_table = kzalloc(sizeof(*uid_table), GFP_KERNEL);
	if (!uid_table) {
		pr_err("kmalloc uid_table err\n");
		return -1;
	}
	uid_table->capacity = FN_MAX_UIDS;
	rwlock_init(&uid_table->lock);

	report_table = kzalloc(sizeof(*report_table), GFP_ATOMIC);
	if (!report_table) {
		pr_err("kmalloc report_)info_table err\n");
		goto err_uid;
	}
	report_table->size = FN_RING_SIZE;
	spin_lock_init(&report_table->lock);
	init_waitqueue_head(&report_table->wq);

	if (alloc_chrdev_region(&fn_devno, 0, 1, "freezenet") < 0)
		goto err_rt;
	cdev_init(&fn_cdev, &freezenet_fops);
	fn_cdev.owner = NULL;
	if (cdev_add(&fn_cdev, fn_devno, 1))
		goto err_region;
	fn_class = class_create("freezenet");
	if (IS_ERR(fn_class))
		goto err_cdev;
	fn_dev = device_create(fn_class, NULL, fn_devno, NULL, "%s", "freezenet");
	if (IS_ERR(fn_dev)) {
		class_destroy(fn_class);
		goto err_cdev;
	}
	return 0;
err_cdev:
	cdev_del(&fn_cdev);
err_region:
	unregister_chrdev_region(fn_devno, 1);
err_rt:
	kfree(report_table);
	report_table = NULL;
err_uid:
	kfree(uid_table);
	uid_table = NULL;
	return -1;
}

static void exit_device(void)
{
	cdev_del(&fn_cdev);
	unregister_chrdev_region(fn_devno, 1);
	device_destroy(fn_class, fn_devno);
	class_destroy(fn_class);
	kfree(report_table);
	report_table = NULL;
	kfree(uid_table);
	uid_table = NULL;
}

/*
 * 4.14: __send_signal() called a handler registered with
 * register_signal_handle("freezed", cb) for SIGQUIT/SIGABRT/SIGKILL/SIGTERM.
 * GKI 6.18: use android_vh_do_send_sig_info instead.
 */
static void freezenet_vh_send_sig(void *data, int sig, struct task_struct *killer,
				  struct task_struct *dst)
{
	if (sig != SIGQUIT && sig != SIGABRT && sig != SIGKILL && sig != SIGTERM)
		return;
	signal_callback(from_kuid(&init_user_ns, task_uid(dst)), sig);
}

static int __init freezenet_init(void)
{
	if (init_device() < 0)
		return -1;
	register_trace_android_vh_do_send_sig_info(freezenet_vh_send_sig, NULL);
	return 0;
}

static void __exit freezenet_exit(void)
{
	unregister_trace_android_vh_do_send_sig_info(freezenet_vh_send_sig, NULL);
	tracepoint_synchronize_unregister();
	exit_device();
}

module_init(freezenet_init);
module_exit(freezenet_exit);
MODULE_DESCRIPTION("Transsion freezenet app-freezer helper");
MODULE_LICENSE("GPL");
