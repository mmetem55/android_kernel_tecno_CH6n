/* SPDX-License-Identifier: GPL-2.0 */
/*
 * compat_alloc_user_space() / set_fs(KERNEL_DS) replacement for ported 4.14 compat ioctls.
 *
 * Usage in a driver file (single translation unit):
 *   #include <ch6n/compat-kuser.h>      (after all other includes)
 *   static long my_compat_ioctl(...) { long r; ch6n_kmode_enter(); r = __my_compat_ioctl(...); ch6n_kmode_exit(); return r; }
 * While kmode is active, copy_from_user()/copy_to_user() issued by the same task accept
 * kernel pointers and compat_alloc_user_space() returns kernel scratch memory.
 */
#ifndef __CH6N_COMPAT_KUSER_H__
#define __CH6N_COMPAT_KUSER_H__
#include <linux/list.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/string.h>

/*
 * One context per task inside a compat ioctl. There must be no lock held across
 * the ioctl: some of them sleep until another thread issues a second ioctl.
 */
struct ch6n_kmode_ctx {
	struct list_head node;
	struct task_struct *task;
	void *scratch[8];
	unsigned long size[8];
	int nscratch;
};

/*
 * CH6N_KUSER_SHARED: state is defined once in the TU that sets CH6N_KUSER_DEFINE and shared with the
 * other TUs of the same module (needed when the native ioctl lives in another .c than the compat one).
 */
#ifdef CH6N_KUSER_SHARED
# ifdef CH6N_KUSER_DEFINE
DEFINE_SPINLOCK(ch6n_kmode_lock);
LIST_HEAD(ch6n_kmode_list);
# else
extern spinlock_t ch6n_kmode_lock;
extern struct list_head ch6n_kmode_list;
# endif
#else
static DEFINE_SPINLOCK(ch6n_kmode_lock);
static LIST_HEAD(ch6n_kmode_list);
#endif

static inline struct ch6n_kmode_ctx *ch6n_kmode_find(void)
{
	struct ch6n_kmode_ctx *c, *found = NULL;
	unsigned long flags;

	spin_lock_irqsave(&ch6n_kmode_lock, flags);
	list_for_each_entry(c, &ch6n_kmode_list, node)
		if (c->task == current) {
			found = c;
			break;
		}
	spin_unlock_irqrestore(&ch6n_kmode_lock, flags);
	return found;
}

static inline void ch6n_kmode_enter(void)
{
	struct ch6n_kmode_ctx *c = kzalloc(sizeof(*c), GFP_KERNEL | __GFP_NOFAIL);
	unsigned long flags;

	c->task = current;
	spin_lock_irqsave(&ch6n_kmode_lock, flags);
	list_add(&c->node, &ch6n_kmode_list);
	spin_unlock_irqrestore(&ch6n_kmode_lock, flags);
}

static inline void ch6n_kmode_exit(void)
{
	struct ch6n_kmode_ctx *c = ch6n_kmode_find();
	unsigned long flags;

	if (!c)
		return;
	spin_lock_irqsave(&ch6n_kmode_lock, flags);
	list_del(&c->node);
	spin_unlock_irqrestore(&ch6n_kmode_lock, flags);
	while (c->nscratch > 0)
		kfree(c->scratch[--c->nscratch]);
	kfree(c);
}

static inline void __user *compat_alloc_user_space(unsigned long len)
{
	struct ch6n_kmode_ctx *c = ch6n_kmode_find();
	void *p;

	if (!c || c->nscratch >= 8)
		return NULL;
	p = kzalloc(len, GFP_KERNEL);
	if (p) {
		c->size[c->nscratch] = len;
		c->scratch[c->nscratch++] = p;
	}
	return (void __user *)p;
}

static inline bool ch6n_is_scratch(const void __user *u)
{
	struct ch6n_kmode_ctx *c = ch6n_kmode_find();
	int i;

	if (!c)
		return false;
	for (i = 0; i < c->nscratch; i++)
		if ((const char __force *)u >= (char *)c->scratch[i] &&
		    (const char __force *)u < (char *)c->scratch[i] + c->size[i])
			return true;
	return false;
}

static inline unsigned long ch6n_cfu(void *to, const void __user *from, unsigned long n)
{
	if (ch6n_is_scratch(from)) {
		memcpy(to, (const void __force *)from, n);
		return 0;
	}
	return copy_from_user(to, from, n);
}

static inline unsigned long ch6n_ctu(void __user *to, const void *from, unsigned long n)
{
	if (ch6n_is_scratch(to)) {
		memcpy((void __force *)to, from, n);
		return 0;
	}
	return copy_to_user(to, from, n);
}
/* scratch (kernel) side accessors for converted structs */
#define ch6n_k_put(x, p)	((*(p)) = (x), 0)
#define ch6n_k_get(x, p)	((x) = *(p), 0)
#define copy_from_user(t, f, n)	ch6n_cfu(t, f, n)
#define copy_to_user(t, f, n)	ch6n_ctu(t, f, n)
#endif
