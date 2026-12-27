// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion tranlog: in-kernel log/event channel exported to user space.
 *
 * Reconstructed from the stock CH6n (Tecno Camon 18) 4.14.186 kernel.
 *   /dev/tranlog_user   (misc minor 254, fallback dynamic) 256 KiB record fifo
 *   /dev/tranlog_kernel (misc minor 253, fallback dynamic)  32 KiB record fifo
 *   /sys/kernel/tranv/  non-volatile key/value list (tranlog_{get,set}nv_*)
 *
 * Each record in the fifo is struct tranlog_rec (0x44 byte header + payload).
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/kfifo.h>
#include <linux/mutex.h>
#include <linux/poll.h>
#include <linux/uio.h>
#include <linux/rtc.h>
#include <linux/timekeeping.h>
#include <linux/sysfs.h>
#include <linux/kobject.h>
#include <linux/list.h>
#include <linux/string.h>
#include "tranlog.h"

#define TRANLOG_USER_SIZE	0x40000
#define TRANLOG_KERNEL_SIZE	0x8000

struct tranlog_rec {
	char tag[32];
	char time[24];
	int  type;
	int  kind;
	int  len;
	char data[];
};

struct tranlog_dev {
	struct miscdevice misc;		/* ->name is kstrdup()ed */
	struct kfifo_rec_ptr_2 fifo;		/* record fifo (recsize 2) */
	wait_queue_head_t wq;
	struct mutex mutex;
	struct list_head list;
	int index;
	int max_rec;
};

static LIST_HEAD(tranlog_devs);
static LIST_HEAD(tranlog_nvs);
static int tranlog_index;
struct tranlog_dev *tranlog_kernel_dev;
EXPORT_SYMBOL(tranlog_kernel_dev);

/* watched non-volatile value: name (0x20), value @0x20, type @0x28, list @0x30 */
struct tranlog_nv {
	char name[32];
	long long val;
	int type;		/* 1 = int, 4 = long */
	struct list_head list;
};

static struct tranlog_nv *nv_find(const char *key)
{
	struct tranlog_nv *nv;

	list_for_each_entry(nv, &tranlog_nvs, list)
		if (!strcmp(nv->name, key))
			return nv;
	return NULL;
}

int tranlog_getnv_s32(const char *key, int def)
{
	struct tranlog_nv *nv;

	if (!tranlog_kernel_dev)
		return def;
	mutex_lock(&tranlog_kernel_dev->mutex);
	nv = nv_find(key);
	if (nv)
		def = (int)nv->val;
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return def;
}
EXPORT_SYMBOL(tranlog_getnv_s32);

long tranlog_getnv_s64(const char *key, int def)
{
	struct tranlog_nv *nv;
	long ret = def;

	if (!tranlog_kernel_dev)
		return def;
	mutex_lock(&tranlog_kernel_dev->mutex);
	nv = nv_find(key);
	if (nv)
		ret = (int)nv->val;
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return ret;
}
EXPORT_SYMBOL(tranlog_getnv_s64);

/* caller holds dev->mutex */
void __tranlog_local_locked(const char *tag, int type, int kind,
				   const char *buf, int len)
{
	struct tranlog_dev *dev = tranlog_kernel_dev;
	struct tranlog_rec *rec;
	struct rtc_time tm;
	
	int sz = len + sizeof(*rec);

	if (!dev)
		return;

	rtc_time64_to_tm(ktime_get_real_seconds() - (sys_tz.tz_minuteswest * 60), &tm);

	rec = kmalloc(sz, GFP_KERNEL);
	if (!rec)
		return;
	memset(rec, 0, sizeof(*rec));
	snprintf(rec->tag, sizeof(rec->tag), "%s", tag);
	snprintf(rec->time, sizeof(rec->time), "%d-%02d-%02d %02d:%02d:%02d",
		 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		 tm.tm_hour, tm.tm_min, tm.tm_sec);
	rec->type = type;
	rec->kind = kind;
	rec->len = len;
	memcpy(rec->data, buf, len);

	if (dev->max_rec < sz)
		dev->max_rec = sz + 1;
	kfifo_in(&dev->fifo, rec, sz);
	kfree(rec);
	wake_up_interruptible(&dev->wq);
}

int tranlog_local(const char *tag, const char *fmt, ...)
{
	char buf[0x400];
	va_list ap;

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	memset(buf, 0, sizeof(buf));
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	__tranlog_local_locked(tag, 1, 1, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_local);

int tranlog_dump(const char *tag, const char *fmt, ...)
{
	char buf[300];
	va_list ap;

	if (!tranlog_kernel_dev)
		return -1;
	if (!strncmp("all", tag, 3)) {
		pr_err("[tranlog][tranlog_dump] tag must not set all !!!!!\n");
		return -1;
	}
	mutex_lock(&tranlog_kernel_dev->mutex);
	memset(buf, 0, sizeof(buf));
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	__tranlog_local_locked(tag, 1, 4, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_dump);

int tranlog_dump_trigger(const char *tag)
{
	char trig[16] = "trigger";

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	__tranlog_local_locked(tag, 1, 5, trig, strlen(trig));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_dump_trigger);

/* same as tranlog_local() but flagged so user space does not delete the file */
int tranlog_local_log_nodel(const char *tag, const char *fmt, ...)
{
	char buf[0x400];
	va_list ap;

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	memset(buf, 0, sizeof(buf));
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	__tranlog_local_locked(tag, 0x103, 1, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_local_log_nodel);

/* nv record: type = 0x?0004 | flags << 8 (1=int 2=string 5=s64), key in tag, value as text */
int tranlog_setnv_s32(const char *key, int val, int flags)
{
	char buf[32] = {};

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	snprintf(buf, sizeof(buf) - 1, "%d", val);
	__tranlog_local_locked(key, 0x10004 | (flags << 8), 1, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_setnv_s32);

int tranlog_setnv_s64(const char *key, long long val, int flags)
{
	char buf[32] = {};

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	snprintf(buf, sizeof(buf) - 1, "%lld", val);
	__tranlog_local_locked(key, 0x50004 | (flags << 8), 1, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_setnv_s64);

int tranlog_setnv_string(const char *key, const char *fmt, ...)
{
	char buf[0x400];
	va_list ap;

	if (!tranlog_kernel_dev)
		return -1;
	mutex_lock(&tranlog_kernel_dev->mutex);
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
	va_end(ap);
	__tranlog_local_locked(key, 0x20004, 1, buf, strlen(buf));
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(tranlog_setnv_string);

static ssize_t tranlog_read(struct file *file, char __user *ubuf, size_t count,
			    loff_t *ppos)
{
	struct tranlog_dev *dev = file->private_data;
	char *buf;
	int n, ret;

	if (!dev)
		return -ENOENT;
	buf = kmalloc(dev->max_rec, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	for (;;) {
		if (!kfifo_is_empty(&dev->fifo)) {
			mutex_lock(&dev->mutex);
			n = kfifo_out(&dev->fifo, buf, dev->max_rec);
			break;
		}
		if (file->f_flags & O_NONBLOCK) {
			kfree(buf);
			return -EAGAIN;
		}
		ret = wait_event_interruptible(dev->wq,
					       !kfifo_is_empty(&dev->fifo));
		if (ret) {
			kfree(buf);
			return ret;
		}
	}
	if (n > count) {
		pr_err("[tranlog]reader buffer is too small, kfifo:%d, count:%zu\n",
		       n, count);
		mutex_unlock(&dev->mutex);
		kfree(buf);
		return -EINVAL;
	}
	ret = copy_to_user(ubuf, buf, n) ? -EFAULT : n;
	mutex_unlock(&dev->mutex);
	kfree(buf);
	return ret;
}

static ssize_t tranlog_write_iter(struct kiocb *iocb, struct iov_iter *from)
{
	struct tranlog_dev *dev = iocb->ki_filp->private_data;
	size_t len = iov_iter_count(from);
	void *buf;

	if (!dev)
		return -ENOENT;
	if (dev->max_rec < len)
		dev->max_rec = len + 1;
	buf = kmalloc(len, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	if (copy_from_iter(buf, len, from) != len) {
		kfree(buf);
		return -EINVAL;
	}
	mutex_lock(&dev->mutex);
	kfifo_in(&dev->fifo, buf, len);
	mutex_unlock(&dev->mutex);
	kfree(buf);
	wake_up_interruptible(&dev->wq);
	return len;
}

static unsigned int tranlog_poll(struct file *file, poll_table *wait)
{
	struct tranlog_dev *dev = file->private_data;

	if (!dev)
		return POLLERR;
	poll_wait(file, &dev->wq, wait);
	return kfifo_is_empty(&dev->fifo) ? 0 : POLLIN | POLLRDNORM;
}

static struct tranlog_dev *tranlog_find(int minor)
{
	struct tranlog_dev *dev;

	list_for_each_entry(dev, &tranlog_devs, list)
		if (dev->misc.minor == (minor & 0xfffff))
			return dev;
	return NULL;
}

static int tranlog_open(struct inode *inode, struct file *file)
{
	struct tranlog_dev *dev = tranlog_find(iminor(inode));

	if (!dev)
		return -ENOENT;
	file->private_data = dev;
	return 0;
}

static int tranlog_release(struct inode *inode, struct file *file)
{
	return tranlog_find(iminor(inode)) ? 0 : -ENOENT;
}

static const struct file_operations tranlog_fops = {
	.owner		= THIS_MODULE,
	.read		= tranlog_read,
	.write_iter	= tranlog_write_iter,
	.poll		= tranlog_poll,
	.open		= tranlog_open,
	.release	= tranlog_release,
	.llseek		= noop_llseek,
};

static struct tranlog_dev *create_tranlog_device(const char *name, int size,
						 int minor)
{
	struct tranlog_dev *dev = kzalloc(sizeof(*dev), GFP_KERNEL);

	if (!dev) {
		pr_err("[tranlog]%s:%s failed\n", __func__, name);
		return NULL;
	}
	if (kfifo_alloc(&dev->fifo, size, GFP_KERNEL)) {
		pr_err("[tranlog]error kfifo_alloc:%s\n", name);
		goto free_dev;
	}
	dev->misc.fops = &tranlog_fops;
	dev->index = tranlog_index++;
	dev->misc.minor = minor;
	dev->misc.name = kstrdup(name, GFP_KERNEL);
	if (!dev->misc.name)
		goto free_fifo;
	if (misc_register(&dev->misc)) {
		pr_err("[tranlog]%s:register %s misc device failed\n",
		       __func__, name);
		kfree(dev->misc.name);
		goto free_fifo;
	}
	init_waitqueue_head(&dev->wq);
	mutex_init(&dev->mutex);
	list_add_tail(&dev->list, &tranlog_devs);
	return dev;
free_fifo:
	kfifo_free(&dev->fifo);
free_dev:
	kfree(dev);
	return NULL;
}

/* /sys/kernel/tranv/nvlist: write "<name> <value>" to update a watched nv */
static ssize_t nvlist_store(struct kobject *k, struct kobj_attribute *a,
			    const char *buf, size_t count)
{
	struct tranlog_nv *nv;
	char *key, *val;
	int len;

	if (!tranlog_kernel_dev)
		return -1;
	len = strlen(buf);
	if (len <= 2)
		return -1;
	key = kmalloc(len + 1, GFP_KERNEL);
	val = kmalloc(len + 1, GFP_KERNEL);
	if (!key || !val) {
		kfree(key);
		kfree(val);
		return -1;
	}
	if (sscanf(buf, "%s %s", key, val) == 2) {
		mutex_lock(&tranlog_kernel_dev->mutex);
		nv = nv_find(key);
		if (nv) {
			if (nv->type == 4) {
				nv->val = simple_strtol(val, NULL, 10);
			} else if (nv->type == 1) {
				int v = 0;

				if (kstrtoint(val, 10, &v))
					v = 0;
				nv->val = v;
			}
		}
		mutex_unlock(&tranlog_kernel_dev->mutex);
	}
	kfree(key);
	kfree(val);
	return count;
}
static struct kobj_attribute nvlist_attr = __ATTR(nvlist, 0220, NULL, nvlist_store);
static struct attribute *tranv_attrs[] = { &nvlist_attr.attr, NULL };
static const struct attribute_group tranv_group = { .attrs = tranv_attrs };

/* register a name whose value user space may update through nvlist */
int set_nv_watchlist(const char *name, unsigned int type)
{
	struct tranlog_nv *nv;

	if (!tranlog_kernel_dev)
		return -1;
	if (nv_find(name))
		return 0;
	nv = kzalloc(sizeof(*nv), GFP_KERNEL);
	if (!nv) {
		pr_err("[tranlog]malloc watchlist error\n");
		return -1;
	}
	mutex_lock(&tranlog_kernel_dev->mutex);
	strncpy(nv->name, name, 0x1f);
	if ((type | 4) == 5)		/* 1 or 5 */
		nv->type = type;
	list_add_tail(&nv->list, &tranlog_nvs);
	mutex_unlock(&tranlog_kernel_dev->mutex);
	return 0;
}
EXPORT_SYMBOL(set_nv_watchlist);

/* ---- binary message builder, submitted as kind-2 records ---- */
struct tranlog_msg *alloc_msg(void)
{
	return kzalloc(sizeof(struct tranlog_msg), GFP_KERNEL);
}
EXPORT_SYMBOL(alloc_msg);

static void msg_append(struct tranlog_msg *msg, const char *key, char *val, int type)
{
	struct tranlog_msg_item *it, *p;

	if (!msg)
		return;
	it = kzalloc(sizeof(*it), GFP_KERNEL);
	if (!it) {
		kfree(val);
		return;
	}
	it->key = kstrdup(key, GFP_KERNEL);
	if (!it->key) {
		kfree(val);
		kfree(it);
		return;
	}
	it->val = val;
	it->type = type;
	if (!msg->head) {
		msg->head = it;
		return;
	}
	for (p = msg->head; p->next; p = p->next)
		;
	p->next = it;
}

void msg_put_int(struct tranlog_msg *msg, const char *key, int val)
{
	char *v = kzalloc(32, GFP_KERNEL);

	if (v) {
		snprintf(v, 0x1f, "%d", val);
		msg_append(msg, key, v, 1);
	}
}
EXPORT_SYMBOL(msg_put_int);

void msg_put_long(struct tranlog_msg *msg, const char *key, long val)
{
	char *v = kzalloc(32, GFP_KERNEL);

	if (v) {
		snprintf(v, 0x1f, "%ld", val);
		msg_append(msg, key, v, 4);
	}
}
EXPORT_SYMBOL(msg_put_long);

void msg_put_ll(struct tranlog_msg *msg, const char *key, long long val)
{
	char *v = kzalloc(32, GFP_KERNEL);

	if (v) {
		snprintf(v, 0x1f, "%lld", val);
		msg_append(msg, key, v, 5);
	}
}
EXPORT_SYMBOL(msg_put_ll);

void msg_put_string(struct tranlog_msg *msg, const char *key, const char *val)
{
	char *v = kstrdup(val, GFP_KERNEL);

	if (v)
		msg_append(msg, key, v, 2);
}
EXPORT_SYMBOL(msg_put_string);

void free_msg(struct tranlog_msg *msg)
{
	struct tranlog_msg_item *it = msg ? msg->head : NULL, *next;

	while (it) {
		next = it->next;
		if (it->type == 1 || it->type == 2 || it->type == 4 || it->type == 5) {
			kfree(it->key);
			kfree(it->val);
		}
		kfree(it);
		it = next;
	}
}
EXPORT_SYMBOL(free_msg);

/*
 * layout: int count; u64 stamp (+4); int flags (+0xc); then per item
 *   { int type; int keylen+1; int vallen; key ; value } with value binary
 *   for int/long/long long and a NUL terminated string for strings.
 */
void submit_msg(struct tranlog_msg *msg, int flags, u64 stamp, const char *tag)
{
	struct tranlog_msg_item *it;
	char *buf;
	int off = 0x10, count = 0;

	if (!tag || !tranlog_kernel_dev || !msg || !msg->head || !*tag)
		return;
	mutex_lock(&tranlog_kernel_dev->mutex);
	buf = kzalloc(PAGE_SIZE, GFP_KERNEL);
	if (!buf) {
		mutex_unlock(&tranlog_kernel_dev->mutex);
		return;
	}
	*(int *)(buf + 0xc) = flags;
	*(u64 *)(buf + 4) = stamp;
	for (it = msg->head; it; it = it->next) {
		int klen, vlen;

		if (!it->key || !it->val)
			continue;
		klen = strlen(it->key);
		switch (it->type) {
		case 1: vlen = 4; break;
		case 2: vlen = strlen(it->val) + 1; break;
		case 4:
		case 5: vlen = 8; break;
		default: vlen = 0; break;
		}
		*(int *)(buf + off) = it->type;
		*(int *)(buf + off + 4) = klen + 1;
		*(int *)(buf + off + 8) = vlen;
		off += 12;
		memcpy(buf + off, it->key, klen);
		off += klen + 1;
		switch (it->type) {
		case 1: {
			int v;

			if (kstrtoint(it->val, 10, &v))
				v = 0;
			*(int *)(buf + off) = v;
			off += 4;
			break;
		}
		case 2:
			memcpy(buf + off, it->val, vlen);
			off += vlen;
			break;
		case 4:
			*(long *)(buf + off) = simple_strtol(it->val, NULL, 10);
			off += 8;
			break;
		case 5: {
			long long v;

			if (kstrtoll(it->val, 10, &v))
				v = 0;
			*(long long *)(buf + off) = v;
			off += 8;
			break;
		}
		}
		count++;
	}
	*(int *)buf = count;
	__tranlog_local_locked(tag, 1, 2, buf, off);
	kfree(buf);
	mutex_unlock(&tranlog_kernel_dev->mutex);
}
EXPORT_SYMBOL(submit_msg);

/* user visible charge-analysis upload throttle (kernel/power/tran_battery) */
int g_tran_last_current_value, g_tran_jeita_iiput_later;
static int tran_last_reason;
static int tran_reason_done[4], tran_upload_cnt;
EXPORT_SYMBOL(g_tran_last_current_value);
EXPORT_SYMBOL(g_tran_jeita_iiput_later);

void tranlog_data_upload(int reason)
{
	if (reason == 5 || reason == 10) {
		if (g_tran_last_current_value != g_tran_jeita_iiput_later) {
			tranlog_local("charge_analysis", "%d", reason);
			tranlog_local("charge_thermal", "%d", g_tran_jeita_iiput_later);
			g_tran_last_current_value = g_tran_jeita_iiput_later;
		}
		if (tran_last_reason != reason)
			tran_last_reason = reason;
		return;
	}
	if (++tran_upload_cnt > 0x32) {
		tran_upload_cnt = 0;
		memset(tran_reason_done, 0, sizeof(tran_reason_done));
	}
	if (reason < 5 && !tran_reason_done[reason - 1]) {
		tran_reason_done[reason - 1] = 1;
		tranlog_local("charge_analysis", "%d", reason);
	}
}
EXPORT_SYMBOL(tranlog_data_upload);

static int __init tranlog_init(void)
{
	struct kobject *kobj;

	if (!create_tranlog_device("tranlog_user", TRANLOG_USER_SIZE, 0xfe))
		create_tranlog_device("tranlog_user", TRANLOG_USER_SIZE, MISC_DYNAMIC_MINOR);
	tranlog_kernel_dev = create_tranlog_device("tranlog_kernel", TRANLOG_KERNEL_SIZE, 0xfd);
	if (!tranlog_kernel_dev)
		tranlog_kernel_dev = create_tranlog_device("tranlog_kernel",
							   TRANLOG_KERNEL_SIZE,
							   MISC_DYNAMIC_MINOR);
	kobj = kobject_create_and_add("tranv", kernel_kobj);
	if (!kobj) {
		pr_err("[tranlog]create nv sysfs kobj failed");
	} else if (sysfs_create_group(kobj, &tranv_group)) {
		kobject_put(kobj);
		pr_err("[tranlog]create nv sysfs group failed");
	}
	athena_ctl_init();
	cloudengine_config_init();
	cloudengine_ctl_init();
	return 0;
}

static void __exit tranlog_exit(void)
{
	struct tranlog_dev *dev, *tmp;

	tranlog_kernel_dev = NULL;
	list_for_each_entry_safe(dev, tmp, &tranlog_devs, list) {
		pr_err("[tranlog]index=%d", dev->index);
		kfree(dev->misc.name);
		misc_deregister(&dev->misc);
		kfifo_free(&dev->fifo);
		list_del(&dev->list);
		kfree(dev);
	}
	athena_ctl_exit();
	cloudengine_config_exit();
	cloudengine_ctl_exit();
}

module_init(tranlog_init);
module_exit(tranlog_exit);
MODULE_DESCRIPTION("Transsion tranlog event/log channel");
MODULE_LICENSE("GPL");
