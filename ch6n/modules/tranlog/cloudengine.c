// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion CloudEngine (kernel side).
 *
 *  /dev/tranlog_reg      (minor 0xfa, 16 KiB record fifo) kernel -> user: one
 *                        record per registered module {id[32], ver[32], state}
 *  /dev/tranlog_config   (minor 0xfb, 8 KiB fifo) generic config channel
 *  /dev/tranlog_cloudctl (minor 0xf9) ioctl 'F':
 *        _IOW('F',1,8)  push a config blob {len, id, ver} for one module
 *        _IO ('F',2)    "native booted": replay all registered modules
 *
 * Kernel modules call register_cloudengine_notifier(id, ver, nb) and get the
 * pushed configuration through cloudengine_getConfig()/get*ByContent().
 */
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/kfifo.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/poll.h>
#include <linux/uio.h>
#include <linux/uaccess.h>
#include <linux/notifier.h>
#include <linux/ioctl.h>
#include <linux/string.h>
#include "tranlog.h"

#define CE_TAG		"[CloudEngine_kernel]"
#define CE_ID_MAX	0x20

struct ce_dev {
	struct miscdevice misc;
	struct mutex mutex;
	wait_queue_head_t wq;
	struct kfifo_rec_ptr_2 fifo;
	int max_rec;
};

struct ce_info {		/* registered module / pushed config */
	char *id;
	char *ver;		/* version string, or config content */
	int state;
};

/* tiny pointer array, as in the original arraylist helpers */
struct arraylist {
	unsigned int size;
	unsigned int cap;
	void **data;
};

static struct arraylist *al_create(void)
{
	struct arraylist *a = kzalloc(sizeof(*a), GFP_KERNEL);

	if (!a)
		return NULL;
	a->data = kcalloc(4, sizeof(void *), GFP_KERNEL);
	a->cap = 4;
	return a;
}

static void al_grow(struct arraylist *a, unsigned int need)
{
	unsigned int c = a->cap;

	if (c >= need)
		return;
	while (c < need)
		c <<= 1;
	a->data = krealloc(a->data, c * sizeof(void *), GFP_KERNEL | __GFP_ZERO);
	a->cap = c;
}

static void al_add(struct arraylist *a, void *p)
{
	al_grow(a, a->size + 1);
	a->data[a->size++] = p;
}

static void al_destroy(struct arraylist *a)
{
	kfree(a->data);
	kfree(a);
}

static struct ce_dev *ce_reg, *ce_cfg, *ce_ctl;
static struct arraylist *ce_configs;	/* ce_info: pushed from user space */
static struct arraylist *ce_infos;	/* ce_info: registered by modules   */
static bool g_native_boot;
static BLOCKING_NOTIFIER_HEAD(ce_chain);

struct ce_rec {
	char id[CE_ID_MAX];
	char ver[CE_ID_MAX];
	int state;
};

void cloud_engine_local_locked(const char *id, const char *ver, int state)
{
	struct ce_rec *r;

	if (!ver || !id || !ce_reg)
		return;
	r = kzalloc(sizeof(*r), GFP_KERNEL);
	if (!r)
		return;
	snprintf(r->id, sizeof(r->id), "%s", id);
	snprintf(r->ver, sizeof(r->ver), "%s", ver);
	r->state = state;
	if (ce_reg->max_rec < (int)sizeof(*r))
		ce_reg->max_rec = sizeof(*r) + 1;
	mutex_lock(&ce_reg->mutex);
	kfifo_in(&ce_reg->fifo, r, sizeof(*r));
	mutex_unlock(&ce_reg->mutex);
	kfree(r);
	wake_up_interruptible(&ce_reg->wq);
}

/* ---- generic fifo device file ops (reg and config share them) ---- */
static ssize_t ce_read_common(struct file *file, char __user *ubuf, size_t count)
{
	struct ce_dev *dev = file->private_data;
	char *buf;
	int n, ret;

	if (!dev)
		return -ENOENT;
	buf = kmalloc(dev->max_rec, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	while (kfifo_is_empty(&dev->fifo)) {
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
	memset(buf, 0, dev->max_rec);
	mutex_lock(&dev->mutex);
	n = kfifo_out(&dev->fifo, buf, dev->max_rec);
	if (n > count) {
		pr_err(CE_TAG "reader buffer is too small, kfifo:%d, count:%zu\n", n, count);
		mutex_unlock(&dev->mutex);
		kfree(buf);
		return -EINVAL;
	}
	ret = copy_to_user(ubuf, buf, n) ? -EFAULT : n;
	mutex_unlock(&dev->mutex);
	kfree(buf);
	return ret;
}

static ssize_t ce_write_common(struct kiocb *iocb, struct iov_iter *from)
{
	struct ce_dev *dev = iocb->ki_filp->private_data;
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

static ssize_t ce_reg_read(struct file *f, char __user *b, size_t n, loff_t *o)
{ return ce_read_common(f, b, n); }
static ssize_t ce_cfg_read(struct file *f, char __user *b, size_t n, loff_t *o)
{ return ce_read_common(f, b, n); }

static unsigned int ce_poll_common(struct file *file, poll_table *wait)
{
	struct ce_dev *dev = file->private_data;

	if (!dev)
		return POLLERR;
	poll_wait(file, &dev->wq, wait);
	return kfifo_is_empty(&dev->fifo) ? 0 : POLLIN | POLLRDNORM;
}

static int ce_reg_open(struct inode *i, struct file *f)
{
	if (!ce_reg)
		return -1;
	if (!f->private_data)
		f->private_data = ce_reg;
	return 0;
}

static int ce_cfg_open(struct inode *i, struct file *f)
{
	if (!ce_cfg)
		return -1;
	if (!f->private_data)
		f->private_data = ce_cfg;
	return 0;
}

static int ce_release(struct inode *i, struct file *f) { return 0; }

static const struct file_operations ce_reg_fops = {
	.owner = THIS_MODULE, .read = ce_reg_read, .write_iter = ce_write_common,
	.poll = ce_poll_common, .open = ce_reg_open, .release = ce_release,
};
static const struct file_operations ce_cfg_fops = {
	.owner = THIS_MODULE, .read = ce_cfg_read, .write_iter = ce_write_common,
	.poll = ce_poll_common, .open = ce_cfg_open, .release = ce_release,
};

/* ---- ctl device ---- */
#define CE_IOC_CONFIG	_IOW('F', 1, long long)
#define CE_IOC_BOOT	_IO('F', 2)

static void ce_info_free(struct ce_info *i)
{
	if (!i)
		return;
	kfree(i->id);
	kfree(i->ver);
	kfree(i);
}

static void ce_replace_or_add(struct arraylist *al, struct ce_info *info)
{
	unsigned int i;

	for (i = 0; i < al->size; i++) {
		struct ce_info *old = al->data[i];

		if (!strcmp(old->id, info->id)) {
			al->data[i] = info;
			return;
		}
	}
	al_add(al, info);
}

static long ce_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct ce_dev *dev = file->private_data;
	struct ce_info *cec;
	unsigned int i, idlen, verlen;
	u32 total;
	u8 *buf;

	if (!dev)
		return -ENOENT;
	if (_IOC_TYPE(cmd) != 'F')
		return -EINVAL;
	pr_err(CE_TAG "%s cmd = %d\n", "cloud_engine_ioctl", cmd);

	if (cmd == _IO('F', 2)) {
		g_native_boot = true;
		if (!ce_infos)
			return 0;
		for (i = 0; i < ce_infos->size; i++) {
			struct ce_info *in = ce_infos->data[i];

			cloud_engine_local_locked(in->id, in->ver, 1);
		}
		return 0;
	}
	if (cmd != _IOW('F', 1, long long))
		return 0;

	mutex_lock(&dev->mutex);
	cec = kzalloc(sizeof(*cec), GFP_KERNEL);
	if (!cec) {
		pr_err(CE_TAG "[cloud engine kernel] malloc cec failed\n");
		goto fail_unlock;
	}
	if (get_user(total, (u32 __user *)arg)) {
		pr_err(CE_TAG "[cloud engine kernel] get len size error\n");
		goto fail_cec;
	}
	buf = kmalloc(total, GFP_KERNEL);
	if (!buf) {
		pr_err(CE_TAG "[cloud engine kernel] alloc buf failed!!!\n");
		goto fail_cec;
	}
	if (copy_from_user(buf, (void __user *)arg, total)) {
		pr_err(CE_TAG "[cloud engine kernel] copy_from_user failed!!!\n");
		kfree(buf);
		goto fail_cec;
	}
	idlen = buf[4];
	cec->id = kmalloc(idlen + 1, GFP_KERNEL);
	if (!cec->id) {
		pr_err(CE_TAG "[cloud engine kernel] malloc cec->id failed\n");
		kfree(buf);
		goto fail_cec;
	}
	memcpy(cec->id, buf + 8, idlen);
	cec->id[idlen] = 0;
	verlen = buf[8 + idlen];
	cec->ver = kmalloc(verlen + 1, GFP_KERNEL);
	if (!cec->ver) {
		pr_err(CE_TAG "[cloud engine kernel] malloc cec->config failed\n");
		kfree(cec->id);
		kfree(buf);
		goto fail_cec;
	}
	memcpy(cec->ver, buf + 12 + idlen, verlen);
	cec->ver[verlen] = 0;
	if (ce_configs)
		ce_replace_or_add(ce_configs, cec);
	kfree(buf);
	mutex_unlock(&dev->mutex);
	blocking_notifier_call_chain(&ce_chain, 0, cec);
	return 0;
fail_cec:
	kfree(cec);
fail_unlock:
	mutex_unlock(&dev->mutex);
	return -EFAULT;
}

static ssize_t ce_ctl_write(struct file *f, const char __user *b, size_t n, loff_t *o)
{ return n; }

static int ce_ctl_open(struct inode *i, struct file *f)
{
	if (!ce_ctl)
		return -1;
	if (!f->private_data)
		f->private_data = ce_ctl;
	return 0;
}

static const struct file_operations ce_ctl_fops = {
	.owner = THIS_MODULE, .write = ce_ctl_write, .unlocked_ioctl = ce_ioctl,
	.open = ce_ctl_open, .release = ce_release,
};

static struct ce_dev *ce_create(const char *name, int minor, int fifosize,
				const struct file_operations *fops)
{
	struct ce_dev *d = kzalloc(sizeof(*d), GFP_KERNEL);

	if (!d) {
		pr_err(CE_TAG "%s: failed\n", "create_device");
		return NULL;
	}
	if (fifosize && kfifo_alloc(&d->fifo, fifosize, GFP_KERNEL)) {
		pr_err(CE_TAG "error kfifo_alloc\n");
		goto free_d;
	}
	d->misc.minor = minor;
	d->misc.fops = fops;
	d->misc.name = kstrdup(name, GFP_KERNEL);
	if (!d->misc.name || misc_register(&d->misc)) {
		pr_err(CE_TAG "%s:register misc device failed", "create_device");
		kfree(d->misc.name);
		if (fifosize)
			kfifo_free(&d->fifo);
		goto free_d;
	}
	if (fifosize)
		init_waitqueue_head(&d->wq);
	mutex_init(&d->mutex);
	return d;
free_d:
	kfree(d);
	return NULL;
}

int cloudengine_config_init(void)
{
	ce_reg = ce_create("tranlog_reg", 0xfa, 0x4000, &ce_reg_fops);
	if (!ce_reg)
		ce_reg = ce_create("tranlog_reg", MISC_DYNAMIC_MINOR, 0x4000, &ce_reg_fops);
	ce_cfg = ce_create("tranlog_config", 0xfb, 0x2000, &ce_cfg_fops);
	if (!ce_cfg)
		ce_cfg = ce_create("tranlog_config", MISC_DYNAMIC_MINOR, 0x2000, &ce_cfg_fops);
	return 0;
}

void cloudengine_config_exit(void)
{
	if (ce_reg) {
		misc_deregister(&ce_reg->misc);
		kfifo_free(&ce_reg->fifo);
		kfree(ce_reg);
		ce_reg = NULL;
	}
	if (ce_cfg) {
		misc_deregister(&ce_cfg->misc);
		kfifo_free(&ce_cfg->fifo);
		kfree(ce_cfg);
		ce_cfg = NULL;
	}
}

int cloudengine_ctl_init(void)
{
	ce_ctl = ce_create("tranlog_cloudctl", 0xf9, 0, &ce_ctl_fops);
	if (!ce_ctl)
		ce_ctl = ce_create("tranlog_cloudctl", MISC_DYNAMIC_MINOR, 0, &ce_ctl_fops);
	ce_configs = al_create();
	ce_infos = al_create();
	return 0;
}

static void al_free_all(struct arraylist *a)
{
	unsigned int i;

	if (!a)
		return;
	for (i = 0; i < a->size; i++)
		ce_info_free(a->data[i]);
	al_destroy(a);
}

void cloudengine_ctl_exit(void)
{
	if (ce_ctl) {
		misc_deregister(&ce_ctl->misc);
		kfree(ce_ctl);
		ce_ctl = NULL;
	}
	al_free_all(ce_configs);
	al_free_all(ce_infos);
	ce_configs = ce_infos = NULL;
}

/* ---- kernel API ---- */
int register_cloudengine_notifier(const char *id, const char *ver,
				  struct notifier_block *nb)
{
	struct ce_info *info;
	int idlen, verlen;

	if (!id || !ver || !nb)
		return -1;
	idlen = strlen(id) + 1;
	verlen = strlen(ver) + 3;
	if (idlen > 0x20 || verlen > 0x20) {
		pr_err(CE_TAG "%s id length or ver length to long [id=%d, ver=%d, max=%d]\n",
		       "register_cloudengine_notifier", idlen, verlen, 0x20);
		return -1;
	}
	pr_err(CE_TAG "%s g_native_boot = %d\n", "register_cloudengine_notifier", g_native_boot);
	info = kzalloc(sizeof(*info), GFP_KERNEL);
	if (!info) {
		pr_err(CE_TAG "%s malloc info failed\n", "register_cloudengine_notifier");
		return -1;
	}
	info->id = kmalloc(idlen, GFP_KERNEL);
	if (!info->id) {
		pr_err(CE_TAG "%s malloc info->id failed\n", "register_cloudengine_notifier");
		goto fail;
	}
	info->ver = kmalloc(verlen, GFP_KERNEL);
	if (!info->ver) {
		pr_err(CE_TAG "%s malloc info->ver failed\n", "register_cloudengine_notifier");
		goto fail;
	}
	snprintf(info->id, idlen, "%s", id);
	snprintf(info->ver, verlen, "%s%s", ver, "+k");
	info->state = 1;
	pr_err(CE_TAG "%s info->id = %s  info->ver = %s info->state = %d \n",
	       "register_cloudengine_notifier", info->id, info->ver, info->state);
	if (ce_infos)
		ce_replace_or_add(ce_infos, info);
	if (g_native_boot)
		cloud_engine_local_locked(id, ver, 1);
	return blocking_notifier_chain_register(&ce_chain, nb);
fail:
	kfree(info->id);
	kfree(info->ver);
	kfree(info);
	return -1;
}
EXPORT_SYMBOL(register_cloudengine_notifier);

void unregister_cloudengine_notifier(const char *id, struct notifier_block *nb)
{
	cloud_engine_local_locked(id, "fake", 0);
	blocking_notifier_chain_unregister(&ce_chain, nb);
}
EXPORT_SYMBOL(unregister_cloudengine_notifier);

void cloudengine_feed_back(const char *id, int state)
{
	cloud_engine_local_locked(id, "feedback", state);
}
EXPORT_SYMBOL(cloudengine_feed_back);

/* returns a kmalloc'ed copy of the config pushed for @id, or NULL */
char *cloudengine_getConfig(const char *id)
{
	unsigned int i;

	if (!ce_configs)
		return NULL;
	for (i = 0; i < ce_configs->size; i++) {
		struct ce_info *c = ce_configs->data[i];

		if (!strcmp(c->id, id))
			return kstrdup(c->ver, GFP_KERNEL);
	}
	return NULL;
}
EXPORT_SYMBOL(cloudengine_getConfig);

/*
 * content is "key+value;key2+value2;..." : find the ';' item containing @key
 * and return the first '+' token of it that does not contain @key.
 */
static char *ce_lookup(const char *content, const char *key)
{
	char *copy, *work, *item, *tok, *ret = NULL;

	if (!content || !key)
		return NULL;
	copy = kstrdup(content, GFP_KERNEL);
	if (!copy)
		return NULL;
	work = copy;
	while ((item = strsep(&work, ";"))) {
		if (!strstr(item, key))
			continue;
		while ((tok = strsep(&item, "+"))) {
			if (!strstr(tok, key)) {
				ret = kstrdup(tok, GFP_KERNEL);
				goto out;
			}
		}
	}
out:
	kfree(copy);
	return ret;
}

char *cloudengine_getStringByContent(const char *content, const char *key)
{
	return ce_lookup(content, key);
}
EXPORT_SYMBOL(cloudengine_getStringByContent);

long cloudengine_getIntByContent(const char *content, const char *key)
{
	char *s = ce_lookup(content, key);
	long v = 0;

	if (s) {
		v = simple_strtol(s, NULL, 10);
		kfree(s);
	}
	return (int)v;
}
EXPORT_SYMBOL(cloudengine_getIntByContent);

char *cloudengine_getStringByID(const char *id, const char *key)
{
	char *cfg, *ret;

	if (!id || !key)
		return NULL;
	cfg = cloudengine_getConfig(id);
	if (!cfg)
		return NULL;
	ret = cloudengine_getStringByContent(cfg, key);
	kfree(cfg);
	return ret;
}
EXPORT_SYMBOL(cloudengine_getStringByID);

int cloudengine_getIntByID(const char *id, const char *key)
{
	char *cfg;
	int ret;

	if (!id || !key)
		return 0;
	cfg = cloudengine_getConfig(id);
	if (!cfg)
		return 0;
	ret = cloudengine_getIntByContent(cfg, key);
	kfree(cfg);
	return ret;
}
EXPORT_SYMBOL(cloudengine_getIntByID);
