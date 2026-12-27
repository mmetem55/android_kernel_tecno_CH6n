// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion F2FS GC / RHI as a loadable module.
 *
 * The 4.14 stock kernel carries these inside fs/f2fs (CONFIG_F2FS_TRAN_GC / _TRAN_RHI /
 * _TRAN_DEFRAGMENT, tran_gc_* @ffffff8008421a50.., tran_rhi_* @ffffff8008427224..).  f2fs is
 * built into GKI and its internals (struct f2fs_sb_info) are private, so this module drives the
 * same policy through the official interfaces only:
 *   - /sys/fs/f2fs/<dev>/{free_segments,dirty_segments,ovp_segments,lifetime_write_kbytes,gc_urgent}
 *   - statfs of /data for the capacity
 *   - the upstream F2FS_IOC_DEFRAGMENT ioctl (stock tran_f2fs_defragment() is that ioctl)
 * and keeps the stock /proc/tran_gc_debug directory interface.
 *
 * The decision logic follows tran_gc_thread_func(): idle detection (20 quiet 1 s polls, no
 * writes, no wakelock), tran_has_enough_free_segment() thresholds by capacity class, urgent GC
 * only while charging, stop conditions on free segment growth, then wait for the eMMC internal
 * GC (emmc_gc_time, 1800 s default).
 */
#undef pr_fmt
#define pr_fmt(fmt) "tran_gc: " fmt

#include <linux/module.h>
#include <linux/kthread.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/namei.h>
#include <linux/statfs.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/delay.h>
#include <linux/fb.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>
#include <linux/pm_wakeup.h>
#include <linux/slab.h>
#include <linux/notifier.h>
#include <linux/timekeeping.h>
#include <linux/kprobes.h>
#include <ch6n/ksym.h>
#include <linux/fs_context.h>
#include "../tranlog/tranlog.h"

extern int tran_get_charger_type(void);		/* mtk_charger */

#define TRAN_GC_VERSION		"v1.5"
#define TRAN_GC_DETECT_LOOPS	20
#define SEG_BLOCKS		512

/* tunables (stock globals @ffffff80098ae4a8..) */
static bool tran_gc_enable = true;
static int emmc_gc_time = 1800;		/* s to wait for the eMMC internal GC */
static int gc_sleep_ms = 400;		/* wait after a skipped GC round */
static int gc_ok_sleep_ms = 1000;	/* wait after a GC round */
static int fix_size_base = 512;
static int inc_gc_seg_threshold = 20;
static int dec_gc_seg_threshold = 20;

static const int fix_size_tbl[4] = { 2048, 3072, 4096, 4096 };
static const int pct_free_tbl[8] = { 100, 100, 100, 80, 80, 80, 60, 60 };
static const int pct_left_tbl[8] = { 80, 80, 80, 70, 70, 70, 60, 60 };

/* statistics shown under /proc/tran_gc_debug */
static atomic_t st_gc_times, st_gc_skip, st_thread_create, st_thread_destroy, st_static_pass,
	st_gc_to_static, st_ssr_times;
static int st_last_phase, st_gc_type, st_has_enough = 1, st_fragmentation, st_need_switch_ssr;
static long st_gc_time_ms, st_data_movement_seg;
static bool tran_urgent_gc_on;
static bool screen_on = true;

static DEFINE_MUTEX(tran_gc_mutex);
static struct task_struct *gc_task;
static DECLARE_WAIT_QUEUE_HEAD(tran_gc_wq);
static struct wakeup_source *tran_gc_ws;
static struct proc_dir_entry *gc_dir;
static char f2fs_dir[64];

/* ------------------------------------------------------------------ */
/* official f2fs sysfs access                                          */
/* ------------------------------------------------------------------ */

static int sysfs_read_str(const char *name, char *buf, size_t len)
{
	char path[128];
	struct file *f;
	loff_t pos = 0;
	ssize_t n;

	snprintf(path, sizeof(path), "/sys/fs/f2fs/%s/%s", f2fs_dir, name);
	f = filp_open(path, O_RDONLY, 0);
	if (IS_ERR(f))
		return PTR_ERR(f);
	n = kernel_read(f, buf, len - 1, &pos);
	filp_close(f, NULL);
	if (n < 0)
		return n;
	buf[n] = 0;
	return 0;
}

static int sysfs_read_ll(const char *name, long long *v)
{
	char buf[32];
	int ret = sysfs_read_str(name, buf, sizeof(buf));

	return ret ? ret : kstrtoll(strim(buf), 10, v);
}

static int sysfs_write_int(const char *name, int v)
{
	char path[128], buf[16];
	struct file *f;
	loff_t pos = 0;
	ssize_t n;

	snprintf(path, sizeof(path), "/sys/fs/f2fs/%s/%s", f2fs_dir, name);
	f = filp_open(path, O_WRONLY, 0);
	if (IS_ERR(f))
		return PTR_ERR(f);
	n = snprintf(buf, sizeof(buf), "%d", v);
	n = kernel_write(f, buf, n, &pos);
	filp_close(f, NULL);
	return n < 0 ? n : 0;
}

/* pick the f2fs instance that backs /data: the largest one */
struct find_ctx {
	struct dir_context ctx;
	char best[64];
	long long best_size;
};

static bool find_actor(struct dir_context *ctx, const char *name, int namlen, loff_t off, u64 ino,
		       unsigned int d_type)
{
	struct find_ctx *fc = container_of(ctx, struct find_ctx, ctx);
	long long free_seg = 0, dirty = 0, size;
	char save[64];

	if (namlen >= (int)sizeof(save) || !strncmp(name, ".", namlen) || !strncmp(name, "..", namlen))
		return true;
	memcpy(save, name, namlen);
	save[namlen] = 0;
	strscpy(f2fs_dir, save, sizeof(f2fs_dir));
	if (sysfs_read_ll("free_segments", &free_seg) || sysfs_read_ll("dirty_segments", &dirty))
		return true;
	size = free_seg + dirty;
	if (size >= fc->best_size) {
		fc->best_size = size;
		strscpy(fc->best, save, sizeof(fc->best));
	}
	return true;
}

static int find_f2fs(void)
{
	struct find_ctx fc = { .ctx.actor = find_actor };
	struct file *d = filp_open("/sys/fs/f2fs", O_RDONLY | O_DIRECTORY, 0);

	if (IS_ERR(d))
		return PTR_ERR(d);
	iterate_dir(d, &fc.ctx);
	filp_close(d, NULL);
	if (!fc.best[0])
		return -ENODEV;
	strscpy(f2fs_dir, fc.best, sizeof(f2fs_dir));
	return 0;
}

static int total_segments(long long *tot, long long *valid_blocks)
{
	struct kstatfs st;
	struct path p;
	int ret = kern_path("/data", LOOKUP_FOLLOW, &p);

	if (ret)
		return ret;
	ret = vfs_statfs(&p, &st);
	path_put(&p);
	if (ret)
		return ret;
	*tot = st.f_blocks / SEG_BLOCKS;
	*valid_blocks = st.f_blocks - st.f_bfree;
	return 0;
}

/* tran_has_enough_free_segment(): true when the free segments are above the capacity thresholds */
static bool has_enough_free_segment(void)
{
	long long tot, used, free_seg = 0, ovp = 0, fix, left;
	int cls, lvl = 0;

	if (total_segments(&tot, &used) || sysfs_read_ll("free_segments", &free_seg))
		return true;
	sysfs_read_ll("ovp_segments", &ovp);
	cls = (int)(tot >> 13);
	fix = tot >> 15 ? 0x1800 : fix_size_tbl[cls & 3];
	left = tot - used / SEG_BLOCKS;
	free_seg -= ovp;
	if (free_seg <= pct_free_tbl[lvl] * fix / 100 && free_seg <= pct_left_tbl[lvl] * left / 100) {
		pr_info("free_segment=%lld, fix_size=%lld, left_space=%lld(precent:%d)\n",
			free_seg, pct_free_tbl[lvl] * fix / 100, left, pct_left_tbl[lvl]);
		return false;
	}
	return true;
}

static bool f2fs_is_writing(long long *last_kb)
{
	long long kb;

	if (sysfs_read_ll("lifetime_write_kbytes", &kb))
		return false;
	if (kb != *last_kb) {
		*last_kb = kb;
		return true;
	}
	return false;
}

/* ------------------------------------------------------------------ */
/* GC thread                                                           */
/* ------------------------------------------------------------------ */

/* ---- tran_rhi: ROM health information, reported through the athena/tranlog framework ----
 * Stock: tran_rhi_init/exit register an athena notifier, tran_rhi_tid_state_changed caches
 * is_tid_enable(0x1970768d44) and tran_rhi_submit_log builds a "rom_health" message
 * (lti, eol, bb, wrd, lvd, gct, w_s, f_s, i_s, v_s) at most once per 0x7e9 << 7 seconds.
 * bb, wrd, lvd, lti and eol come from the eMMC vendor health report (tran_emmc_get_ehr in
 * mtk_msdc); without a report lti/eol fall back to the eMMC sysfs attributes and the rest is 0.
 */
#define TRAN_RHI_TID		0x1970768d44L
#define TRAN_RHI_INTERVAL_S	(0x7e9L << 7)
struct tran_ehr_summary {
	u32 lti, eol, bb, wrd, lvd, avg_erase_tlc;
	bool valid;
};
/*
 * The eMMC vendor health report (tran_emmc_get_ehr) is exported by mtk_msdc, which the device does not load (mtk-sd drives the
 * eMMC). It is looked up when needed, so this module loads either way and falls back to the eMMC sysfs attributes.
 */
static int tran_get_ehr(struct tran_ehr_summary *out)
{
	int (*fn)(struct tran_ehr_summary *) = ch6n_ksym("tran_emmc_get_ehr");

	return fn ? fn(out) : -ENODEV;
}
static bool rhi_tid_enabled;
static long long rhi_last_submit;
static int rhi_lti, rhi_eol;

static int rhi_tid_state_changed(struct notifier_block *nb, unsigned long ev, void *data)
{
	rhi_tid_enabled = is_tid_enable(TRAN_RHI_TID);
	return 0;
}
static struct notifier_block rhi_nb = { .notifier_call = rhi_tid_state_changed };

static int rhi_read_hex(const char *path, int idx_max)
{
	char buf[32] = "";
	struct file *fp = filp_open(path, O_RDONLY, 0);
	loff_t pos = 0;
	unsigned int a = 0, b = 0;
	int n;

	if (IS_ERR(fp))
		return 0;
	kernel_read(fp, buf, sizeof(buf) - 1, &pos);
	filp_close(fp, NULL);
	n = sscanf(buf, "%x %x", &a, &b);
	return n == 2 && idx_max ? max(a, b) : a;
}

static void tran_rhi_submit_log(void)
{
	long long now = ktime_get_boottime_seconds(), f = 0, d = 0, w = 0, tot = 0, used = 0;
	struct tranlog_msg *msg;
	struct tran_ehr_summary ehr = {};

	if (!rhi_tid_enabled)
		return;
	if (rhi_last_submit && now - rhi_last_submit < TRAN_RHI_INTERVAL_S)
		return;
	rhi_last_submit = now;
	if (tran_get_ehr(&ehr) || !ehr.valid) {
		/* no vendor report: lti/eol from the eMMC sysfs attributes, vendor fields stay 0 */
		memset(&ehr, 0, sizeof(ehr));
		ehr.lti = rhi_read_hex("/sys/class/mmc_host/mmc0/mmc0:0001/life_time", 1);
		ehr.eol = rhi_read_hex("/sys/class/mmc_host/mmc0/mmc0:0001/pre_eol_info", 0);
	}
	rhi_lti = ehr.lti;
	rhi_eol = ehr.eol;
	sysfs_read_ll("free_segments", &f);
	sysfs_read_ll("dirty_segments", &d);
	sysfs_read_ll("lifetime_write_kbytes", &w);
	total_segments(&tot, &used);
	msg = alloc_msg();
	if (!msg)
		return;
	msg_put_int(msg, "lti", rhi_lti);
	msg_put_int(msg, "eol", rhi_eol);
	msg_put_int(msg, "bb", (int)ehr.bb);
	msg_put_int(msg, "wrd", (int)ehr.wrd);
	msg_put_int(msg, "lvd", (int)ehr.lvd);
	msg_put_int(msg, "gct", atomic_read(&st_gc_times));
	msg_put_int(msg, "w_s", (int)w);
	msg_put_int(msg, "f_s", (int)f);
	msg_put_int(msg, "i_s", (int)d);
	msg_put_int(msg, "v_s", (int)(tot - f - d));
	submit_msg(msg, 1, TRAN_RHI_TID, "rom_health");
	free_msg(msg);
	pr_info("[tran_rhi]submit log done, %lld\n", now);
}

static void tran_rhi_init(void)
{
	register_athena_notifier(&rhi_nb);
	rhi_tid_enabled = is_tid_enable(TRAN_RHI_TID);
	pr_info("[tran_rhi]%s init.\n", "v1.0");
}

static void tran_rhi_exit(void)
{
	unregister_athena_notifier(&rhi_nb);
	pr_info("[tran_rhi]%s exit.\n", "v1.0");
}


static int tran_gc_thread_func(void *data)
{
	long long last_kb = 0, free0, free_now, no_inc = 0;
	int loop = 0;

	set_freezable();
	atomic_inc(&st_thread_create);
	__pm_stay_awake(tran_gc_ws);
	pr_info("tran_gc_thread_func create\n");
	__pm_relax(tran_gc_ws);

	while (!kthread_should_stop()) {
		/* static detect: wait for an idle device */
		st_last_phase = 1;
		wait_event_freezable_timeout(tran_gc_wq, kthread_should_stop(), HZ);
		if (kthread_should_stop())
			break;
		if (!tran_gc_enable || screen_on) {
			loop = 0;
			continue;
		}
		if (f2fs_is_writing(&last_kb)) {
			pr_info("f2fs is writing data\n");
			loop = 0;
			continue;
		}
		if (has_enough_free_segment()) {
			atomic_inc(&st_static_pass);
			st_has_enough = 1;
			loop = 0;
			continue;
		}
		st_has_enough = 0;
		pr_info("static_detect loop = %d\n", loop);
		if (++loop < TRAN_GC_DETECT_LOOPS)
			continue;
		loop = 0;

		/* heavy GC only while charging (stock: tran_get_charger_type() == 1) */
		if (tran_get_charger_type() != 1)
			continue;
		atomic_inc(&st_gc_to_static);
		st_fragmentation = 1;
		st_last_phase = 2;
		sysfs_read_ll("free_segments", &free0);
		no_inc = 0;
		__pm_stay_awake(tran_gc_ws);
		pr_info("tran gc begin (urgent)\n");
		sysfs_write_int("gc_urgent", 1);
		while (!kthread_should_stop()) {
			msleep(gc_ok_sleep_ms);
			atomic_inc(&st_gc_times);
			st_gc_type = 1;
			if (screen_on || tran_get_charger_type() != 1) {
				pr_info("match: Stop condition 1 (user active / unplugged)\n");
				break;
			}
			if (sysfs_read_ll("free_segments", &free_now))
				break;
			st_data_movement_seg += free_now > free0 ? free_now - free0 : 0;
			if (free_now > free0) {
				free0 = free_now;
				no_inc = 0;
			} else if (++no_inc >= 400) {
				pr_info("match: Stop condition 5, 400 rounds without free segment growth\n");
				break;
			}
			if (has_enough_free_segment()) {
				pr_info("tran gc done\n");
				break;
			}
			if (f2fs_is_writing(&last_kb) && no_inc > inc_gc_seg_threshold) {
				pr_info("match: Stop condition 2, f2fs is writing, switch to SSR\n");
				atomic_inc(&st_ssr_times);
				st_need_switch_ssr = 1;
				break;
			}
		}
		sysfs_write_int("gc_urgent", 0);
		__pm_relax(tran_gc_ws);
		tran_rhi_submit_log();
		/* let the eMMC run its own background GC */
		st_last_phase = 4;
		pr_info("tran_f2fs wait emmc gc begin\n");
		wait_event_freezable_timeout(tran_gc_wq, kthread_should_stop() || screen_on,
					     msecs_to_jiffies(emmc_gc_time * 1000));
		pr_info("tran_f2fs wait emmc gc end\n");
		st_last_phase = 5;
	}
	atomic_inc(&st_thread_destroy);
	sysfs_write_int("gc_urgent", 0);
	return 0;
}

static int tran_gc_thread_create(void)
{
	int ret = 0;

	mutex_lock(&tran_gc_mutex);
	if (!gc_task) {
		if (find_f2fs()) {
			ret = -ENODEV;
		} else {
			gc_task = kthread_run(tran_gc_thread_func, NULL, "f2fs_tran_gc");
			if (IS_ERR(gc_task)) {
				ret = PTR_ERR(gc_task);
				gc_task = NULL;
			}
		}
	}
	mutex_unlock(&tran_gc_mutex);
	return ret;
}

static void tran_gc_thread_destroy(void)
{
	mutex_lock(&tran_gc_mutex);
	if (gc_task) {
		pr_info("destory gc thread\n");
		kthread_stop(gc_task);
		gc_task = NULL;
	}
	mutex_unlock(&tran_gc_mutex);
}

static int tran_gc_fb_event(struct notifier_block *nb, unsigned long ev, void *data)
{
	struct fb_event *e = data;

	if (ev != FB_EVENT_BLANK)
		return 0;
	screen_on = *(int *)e->data == FB_BLANK_UNBLANK;
	if (screen_on)
		wake_up_all(&tran_gc_wq);
	return 0;
}

static struct notifier_block tran_gc_fb_nb = { .notifier_call = tran_gc_fb_event };

/* ------------------------------------------------------------------ */
/* /proc/tran_gc_debug                                                 */
/* ------------------------------------------------------------------ */

struct gc_node {
	const char *name;
	int (*show)(struct seq_file *m, void *v);
};

static int show_long(struct seq_file *m, long v)
{
	seq_printf(m, "%ld\n", v);
	return 0;
}

#define NODE_INT(fn, expr) static int fn(struct seq_file *m, void *v) { return show_long(m, (long)(expr)); }
NODE_INT(n_version, 15)
NODE_INT(n_is_fragmentation, st_fragmentation)
NODE_INT(n_detect_wakelock, 0)
NODE_INT(n_emmc_gc_time, emmc_gc_time)
NODE_INT(n_need_switch_ssr, st_need_switch_ssr)
NODE_INT(n_wake_up_detect_time, gc_sleep_ms)
NODE_INT(n_ssr_gc_times, atomic_read(&st_ssr_times))
NODE_INT(n_gc_time, st_gc_time_ms)
NODE_INT(n_data_movement, st_data_movement_seg)
NODE_INT(n_has_enough, st_has_enough)
NODE_INT(n_gc_type, st_gc_type)
NODE_INT(n_urgent, tran_urgent_gc_on)
NODE_INT(n_static_pass, atomic_read(&st_static_pass))
NODE_INT(n_gc_skip, atomic_read(&st_gc_skip))
NODE_INT(n_gc_times, atomic_read(&st_gc_times))
NODE_INT(n_thr_destroy, atomic_read(&st_thread_destroy))
NODE_INT(n_thr_create, atomic_read(&st_thread_create))
NODE_INT(n_detect_charger, tran_get_charger_type())
NODE_INT(n_gc_to_static, atomic_read(&st_gc_to_static))
NODE_INT(n_last_phase, st_last_phase)
NODE_INT(n_inc_thr, inc_gc_seg_threshold)
NODE_INT(n_dec_thr, dec_gc_seg_threshold)
NODE_INT(n_enable, tran_gc_enable)

static int sys_seg_show(struct seq_file *m, const char *name)
{
	long long v = 0;

	sysfs_read_ll(name, &v);
	seq_printf(m, "%lld\n", v);
	return 0;
}

static int n_free_segment(struct seq_file *m, void *v) { return sys_seg_show(m, "free_segments"); }
static int n_invalid_segment(struct seq_file *m, void *v) { return sys_seg_show(m, "dirty_segments"); }

static int n_total_segment(struct seq_file *m, void *v)
{
	long long t = 0, u = 0;

	total_segments(&t, &u);
	seq_printf(m, "%lld\n", t);
	return 0;
}

static int n_percent_free(struct seq_file *m, void *v)
{
	long long t = 0, u = 0, f = 0;

	total_segments(&t, &u);
	sysfs_read_ll("free_segments", &f);
	seq_printf(m, "%lld\n", t ? f * 100 / t : 0);
	return 0;
}

static int n_f2fs_status(struct seq_file *m, void *v)
{
	long long f = 0, d = 0, w = 0;

	sysfs_read_ll("free_segments", &f);
	sysfs_read_ll("dirty_segments", &d);
	sysfs_read_ll("lifetime_write_kbytes", &w);
	seq_printf(m, "dev:%s free:%lld dirty:%lld written_kb:%lld\n", f2fs_dir, f, d, w);
	return 0;
}

static int n_gc_segment_info(struct seq_file *m, void *v)
{
	return n_f2fs_status(m, v);
}

static int n_rom_health(struct seq_file *m, void *v)
{
	long long f = 0, d = 0, w = 0;
	char eol[16] = "", lti[16] = "";
	struct file *fp;
	loff_t pos = 0;

	sysfs_read_ll("free_segments", &f);
	sysfs_read_ll("dirty_segments", &d);
	sysfs_read_ll("lifetime_write_kbytes", &w);
	fp = filp_open("/sys/class/mmc_host/mmc0/mmc0:0001/pre_eol_info", O_RDONLY, 0);
	if (!IS_ERR(fp)) {
		kernel_read(fp, eol, sizeof(eol) - 1, &pos);
		filp_close(fp, NULL);
	}
	pos = 0;
	fp = filp_open("/sys/class/mmc_host/mmc0/mmc0:0001/life_time", O_RDONLY, 0);
	if (!IS_ERR(fp)) {
		kernel_read(fp, lti, sizeof(lti) - 1, &pos);
		filp_close(fp, NULL);
	}
	seq_printf(m, "lti:%s eol:%s gct:%d w_s:%lld f_s:%lld i_s:%lld\n", strim(lti), strim(eol),
		   atomic_read(&st_gc_times), w, f, d);
	return 0;
}

static int n_unsupport_list(struct seq_file *m, void *v) { return 0; }

static ssize_t tran_urgent_gc_write(struct file *f, const char __user *ubuf, size_t len, loff_t *off)
{
	char *k = memdup_user_nul(ubuf, len);
	int v, ret;

	if (IS_ERR(k))
		return PTR_ERR(k);
	ret = kstrtoint(k, 10, &v);
	kfree(k);
	if (ret)
		return -EINVAL;
	if (v == 0) {
		tran_urgent_gc_on = false;
		tran_gc_thread_destroy();
	} else {
		tran_urgent_gc_on = true;
		tran_gc_thread_create();
	}
	return len;
}

static ssize_t tran_enable_write(struct file *f, const char __user *ubuf, size_t len, loff_t *off)
{
	char *k = memdup_user_nul(ubuf, len);
	int v, ret;

	if (IS_ERR(k))
		return PTR_ERR(k);
	ret = kstrtoint(k, 10, &v);
	kfree(k);
	if (ret)
		return -EINVAL;
	tran_gc_enable = v != 0;
	return len;
}

static int gc_open(struct inode *inode, struct file *file)
{
	return single_open(file, pde_data(inode), NULL);
}

static const struct proc_ops ro_ops = {
	.proc_open = gc_open, .proc_read = seq_read, .proc_lseek = seq_lseek,
	.proc_release = single_release,
};
static const struct proc_ops urgent_ops = {
	.proc_open = gc_open, .proc_read = seq_read, .proc_lseek = seq_lseek,
	.proc_release = single_release, .proc_write = tran_urgent_gc_write,
};
static const struct proc_ops enable_ops = {
	.proc_open = gc_open, .proc_read = seq_read, .proc_lseek = seq_lseek,
	.proc_release = single_release, .proc_write = tran_enable_write,
};

static const struct gc_node nodes[] = {
	{ "version", n_version }, { "is_fragmentation", n_is_fragmentation },
	{ "detect_wakelock", n_detect_wakelock }, { "emmc_gc_time", n_emmc_gc_time },
	{ "need_switch_ssr", n_need_switch_ssr }, { "wake_up_detect_time", n_wake_up_detect_time },
	{ "ssr_gc_times", n_ssr_gc_times }, { "gc_time", n_gc_time },
	{ "data_movement", n_data_movement }, { "has_enough_free_seg", n_has_enough },
	{ "gc_type", n_gc_type }, { "free_segment", n_free_segment },
	{ "invalid_segment", n_invalid_segment }, { "f2fs_status", n_f2fs_status },
	{ "static_pass_times", n_static_pass }, { "gc_skip_times", n_gc_skip },
	{ "gc_times", n_gc_times }, { "thread_destroy_times", n_thr_destroy },
	{ "thread_create_times", n_thr_create }, { "detect_charger_type", n_detect_charger },
	{ "gc_to_static_detect_times", n_gc_to_static }, { "last_phase", n_last_phase },
	{ "total_segment", n_total_segment }, { "percent_of_free_segment", n_percent_free },
	{ "gc_segment_info", n_gc_segment_info }, { "inc_gc_seg_threshold", n_inc_thr },
	{ "dec_gc_seg_threshold", n_dec_thr }, { "rom_health", n_rom_health },
	{ "unsupport_list", n_unsupport_list },
};

/*
 * The stock fstab mounts /data with the Transsion option "tran_gc". It enabled the in-kernel GC thread; that policy is this
 * module now, and f2fs of the GKI kernel does not know the option, so the mount fails with "Unknown parameter 'tran_gc'".
 * A kprobe on f2fs_parse_param() (the parse_param operation of the f2fs fs_context) rewrites the key of exactly this option
 * to "acl" before f2fs parses it. "acl" is a flag that f2fs knows and that is on by default, so the stock fstab line mounts
 * unchanged and f2fs itself is not patched. (A return probe that turned the -ENOPARAM into success did not take effect on
 * this kernel: the Unknown parameter error was still raised.) The key is a kernel copy of the option string, "acl" is
 * shorter than "tran_gc", so it is rewritten in place. Every other option goes through untouched.
 */
static int tran_parse_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct fs_parameter *param = (struct fs_parameter *)regs->regs[1];
	char *key = param ? (char *)param->key : NULL;

	if (key && !strcmp(key, "tran_gc")) {
		memcpy(key, "acl", sizeof("acl"));
		pr_info_once("mount option tran_gc handled\n");
	}
	return 0;
}

static struct kprobe tran_parse_kp = {
	.symbol_name = "f2fs_parse_param",
	.pre_handler = tran_parse_pre,
};

static int __init tran_f2fs_init(void)
{
	int i, ret;

	ret = register_kprobe(&tran_parse_kp);
	if (ret)
		pr_warn("tran_gc mount option not accepted (%d); the fstab must not carry it\n", ret);

	tran_gc_ws = wakeup_source_register(NULL, "tran_gc_usb_wakelock");
	gc_dir = proc_mkdir("tran_gc_debug", NULL);
	if (!gc_dir) {
		pr_err("Could not initialize /proc/tran_gc_debug\n");
		return -ENOMEM;
	}
	for (i = 0; i < ARRAY_SIZE(nodes); i++)
		proc_create_data(nodes[i].name, 0666, gc_dir, &ro_ops, nodes[i].show);
	proc_create_data("tran_urgent_gc", 0666, gc_dir, &urgent_ops, n_urgent);
	proc_create_data("enable", 0666, gc_dir, &enable_ops, n_enable);
	fb_register_client(&tran_gc_fb_nb);
	tran_rhi_init();
	/* the stock thread is created at mount time; start once the data partition is there */
	tran_gc_thread_create();
	pr_info("TRAN_GC %s started.\n", TRAN_GC_VERSION);
	return 0;
}

static void __exit tran_f2fs_exit(void)
{
	unregister_kprobe(&tran_parse_kp);
	tran_gc_thread_destroy();
	tran_rhi_exit();
	fb_unregister_client(&tran_gc_fb_nb);
	proc_remove(gc_dir);
	wakeup_source_unregister(tran_gc_ws);
	pr_info("TRAN_GC %s stopped.\n", TRAN_GC_VERSION);
}

module_init(tran_f2fs_init);
module_exit(tran_f2fs_exit);
MODULE_DESCRIPTION("Transsion F2FS GC policy (official sysfs interfaces)");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("ANDROID_GKI_VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver");
