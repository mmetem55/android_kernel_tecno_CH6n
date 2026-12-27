/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __TRAN_FP_H__
#define __TRAN_FP_H__

#include <linux/types.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/spi/spi.h>
#include <linux/input.h>
#include <linux/notifier.h>
#include <linux/wait.h>
#include <linux/list.h>
#include <linux/workqueue.h>
#include <linux/completion.h>
#include <linux/timer.h>
#include <linux/fs.h>

/* sensor vendor ids (value of the global "tran_fp_type" in the stock kernel) */
enum tran_fp_vendor {
	TRAN_FP_SUNWAVE   = 0,
	TRAN_FP_FORTSENSE = 1,
	TRAN_FP_FPSENSOR  = 2,	/* "fpsensor", chip id 0x71..0x73 */
	TRAN_FP_GOODIX    = 3,
	TRAN_FP_SILEAD    = 4,
	TRAN_FP_CDFINGER  = 5,	/* "fpsdev0" */
	TRAN_FP_OXI       = 6,
	TRAN_FP_FPC       = 7,
	TRAN_FP_FOCALTECH = 8,
	TRAN_FP_EGIS      = 9,
	TRAN_FP_MAX
};

#define TRAN_FP_ID_LEN		16

/* netlink commands sent to the HAL (tran_netlink_send) */
#define TRAN_FP_NL_IRQ		1
#define TRAN_FP_NL_SCREEN_OFF	2
#define TRAN_FP_NL_SCREEN_ON	3
#define TRAN_FP_NL_REMOVE	5

struct tran_fp_dev;

/* per vendor operations (filled by the vendor sub-driver) */
struct tran_fp_vendor_ops {
	const char *name;			/* "goodix_fp", ... */
	int (*irq_init)(struct tran_fp_dev *dev);
	int (*proc_init)(struct tran_fp_dev *dev);
	void (*proc_deinit)(struct tran_fp_dev *dev);
	int (*fb_notifier)(struct notifier_block *nb, unsigned long ev, void *data);
	void (*customize_input_init)(struct tran_fp_dev *dev);
	u32 hold_us[2];				/* 0x304/0x308: reset timing hints */
	/* vendor ioctl: returns -ENOIOCTLCMD when the command is not a vendor one */
	long (*ioctl)(struct tran_fp_dev *dev, unsigned int cmd, unsigned long arg);
};

struct tran_fp_dev {
	dev_t devt;
	struct spi_device *spi;
	struct miscdevice misc;
	struct list_head device_entry;
	struct mutex buf_lock;
	struct mutex release_lock;
	struct input_dev *input;
	struct regulator *vmch;
	u32 vmin_uv, vmax_uv;
	int power_inited;			/* regulator got and voltage set */
	int power_on;
	int reset_gpio;
	int irq_gpio;
	int irq;
	bool irq_enabled;
	int users;
	struct pinctrl *pinctrl;
	struct pinctrl_state *irq_pin, *reset_high, *reset_low;
	struct pinctrl_state *spi_default, *spi_gpio;
	struct wakeup_source *wakelock;
	wait_queue_head_t wq_irq_return;
	struct workqueue_struct *wq;
	struct notifier_block fb_nb;
	bool fb_registered;
	bool screen_on;
	struct sock *nl_sk;
	int nl_pid;
	int vendor;
	const struct tran_fp_vendor_ops *vops;
	u8 chip_id[TRAN_FP_ID_LEN];
	u8 *buf;
	struct proc_dir_entry *proc_fp_id;
	u32 user_cmd_state;

	/* ---- state shared by the vendor sub drivers (stock offsets in comments) ---- */
	int reset_in_progress;			/* 0x320 silead: ignore irq while resetting */
	struct work_struct irq_work;		/* 0x258 */
	struct completion irq_done;		/* 0x328 silead wait-irq */
	int flash_cs_mode;			/* 0x31c silead feature flash cs */
	atomic_t sl_users;			/* 0x38c */
	int scr_off;				/* 0x370 */
	struct wakeup_source *sl_ws;		/* 0x348 */
	struct proc_dir_entry *sl_proc;		/* 0x378 */
	u16 sl_keymap[9];			/* 0x350.. kmap */
	u8 sl_init_a;				/* 0x380 */
	u16 sl_init_b;				/* 0x384 */
	u32 sl_init_c;				/* 0x388 */
	bool fps_inited;			/* 0x1c4 */
	int cancel_wait;			/* 0x1f0 */
	bool fps_screen_on;			/* 0x1f4 */
	int fps_blankon;			/* 0x1f8 */
	int fps_removed;			/* 0x1fc */
	int irq_event;				/* 0x1c8 */
	/* cdfinger */
	struct timer_list cdf_timer;		/* 0x398 */
	struct fasync_struct *cdf_async;	/* 0x3d8 */
	int cdf_poll_flag;			/* 0x390 */
	int cdf_status;				/* 0x3d0 screen on */
	int cdf_new_keymode;			/* 0x3d4 */
	int cdf_irq_flag;			/* 0x3e0 */
	int cdf_int_enabled;			/* 0x3e4 */
	int cdf_key_state;			/* 0x3e8 */
	int cdf_int_mode;			/* 0x3ec */
	struct task_struct *cdf_thread;		/* 0x3c8 */
	u32 spi_speed;				/* 0x458 */
};

/* netlink helper (tran_netlink.c) */
int tran_netlink_init(struct tran_fp_dev *dev);
int tran_netlink_destroy(struct tran_fp_dev *dev);
void tran_netlink_send(struct tran_fp_dev *dev, int cmd);

/* vendor registry, used by the (separate) vendor sub-drivers */
int tran_fp_register_vendor(int vendor, const struct tran_fp_vendor_ops *ops,
			    int (*probe_id)(struct tran_fp_dev *dev, u8 *id));
void tran_fp_unregister_vendor(int vendor);

int tran_fp_identify(const u8 *id, int *vendor);
void tran_fp_report_key_nav_event(struct input_dev *input, const u32 *ev);
int tran_fp_reset_sensor(struct tran_fp_dev *dev, unsigned int hold_us, unsigned int post_us);
int tran_fp_shutdown_sensor(struct tran_fp_dev *dev);
int tran_fp_power_onoff(struct tran_fp_dev *dev, bool on);
int tran_fp_power_init(struct tran_fp_dev *dev, bool on);
void tran_fp_enable_irq(struct tran_fp_dev *dev);
void tran_fp_disable_irq(struct tran_fp_dev *dev);
int tran_fp_spi_transfer(struct tran_fp_dev *dev, void *tx, void *rx, unsigned int len);
int tran_fp_open_clock(struct tran_fp_dev *dev);
int tran_fp_close_clock(struct tran_fp_dev *dev);
int tran_fp_input_init_dev(struct tran_fp_dev *dev);
int tran_fp_vendors_init(void);
void tran_fp_vendors_exit(void);

#endif
