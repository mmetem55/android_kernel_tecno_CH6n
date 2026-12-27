// SPDX-License-Identifier: GPL-2.0
/*
 * Vendor sub drivers of the Transsion fingerprint framework: Silead (silfp), Chipone
 * (fpsensor) and CDFinger.  Reconstructed from the CH6n stock image:
 *   silead   sif_* / silfp_*   @ffffff8008b0f68c..b0fe88 and the SIFP ioctls of tran_fp_ioctl
 *   chipone  cf_* / fpsensor_* @ffffff8008b0dbc8..b0e064 and the FPSENSOR ioctls (0xc004f0xx)
 *   cdfinger cdf_* / cdfinger_* @ffffff8008b0e064..b0e5f8 and the CDFINGER ioctls
 * The ioctl numbers are the ABI of the stock userspace HAL.
 */
#undef pr_fmt
#define pr_fmt(fmt) "tran_fp: " fmt

#include <linux/module.h>
#include <linux/kthread.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/input.h>
#include <linux/fb.h>
#include <linux/gpio.h>
#include <linux/pinctrl/consumer.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/pm_wakeup.h>
#include "tran_fp.h"

#define TFP_DBG(fmt, ...) pr_info("[Tran_FP][Info] " fmt, ##__VA_ARGS__)

static int tran_fp_irq_installed;	/* stock global @0xffffff800a12a068 */

static long put_val(unsigned long arg, const void *p, size_t n)
{
	return copy_to_user((void __user *)arg, p, n) ? -EFAULT : 0;
}

static long get_val(void *p, unsigned long arg, size_t n)
{
	return copy_from_user(p, (void __user *)arg, n) ? -EFAULT : 0;
}

/* ===================================================================== */
/* Silead                                                                  */
/* ===================================================================== */

#define SIFP_IOC_INIT		0x80307310
#define SIFP_IOC_DEINIT		0x7311
#define SIFP_IOC_RESET		0x4001730a
#define SIFP_IOC_ENABLE_IRQ	0x8001730b
#define SIFP_IOC_DISABLE_IRQ	0x730c
#define SIFP_IOC_WAIT_IRQ	0x8001730d
#define SIFP_IOC_CLEAR_IRQ	0x730e
#define SIFP_IOC_PWR_ON		0x7307
#define SIFP_IOC_PWR_OFF	0x7308
#define SIFP_IOC_IRQ_STATUS	0x80017312
#define SIFP_IOC_SCR_STATUS	0x80017314
#define SIFP_IOC_GET_VER	0x800a7315
#define SIFP_IOC_SET_KMAP	0x400e7316
#define SIFP_IOC_ENABLE_CLK	0x7317
#define SIFP_IOC_DISABLE_CLK	0x7318
#define SIFP_IOC_PKG_SIZE	0x80017319
#define SIFP_IOC_DEBUG_LEVEL	0xc001731a
#define SIFP_IOC_WAKELOCK	0x4001731b
#define SIFP_IOC_PWDN		0x4001731c
#define SIFP_IOC_PROC_NODE	0x4020731d
#define SIFP_IOC_SET_FEATURE	0x4001731e

/* the 0x30 byte block returned by SIFP_IOC_INIT (stock data @ffffff800997ec40) */
static u8 sifp_init_blob[0x30] = {
	0x00, 0x08, 0x64, 0x00, 0x00, 0x12, 0x7a, 0x00,
	'/', 'd', 'e', 'v', '/', 's', 'p', 'i', 'd', 'e', 'v', '0', '.', '0', 0, 0,
	0x1e, 0x00, 0x00, 0x00, 0x00, 0xa0, 0x00, 0x11,
	0x51, 0x1e, 0xad, 0x0d, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0,
};
static u8 sifp_debug_level = 1;
static char sifp_proc_name[0x20];

static void silfp_work_func(struct work_struct *work)
{
	struct tran_fp_dev *dev = container_of(work, struct tran_fp_dev, irq_work);

	pr_debug("silfp_work_func running\n");
	tran_netlink_send(dev, TRAN_FP_NL_IRQ);
}

static irqreturn_t silfp_irq_handler(int irq, void *data)
{
	struct tran_fp_dev *dev = data;

	if (!dev->reset_in_progress) {
		pm_wakeup_ws_event(dev->wakelock, 2500, false);
		queue_work_on(smp_processor_id(), dev->wq, &dev->irq_work);
		complete(&dev->irq_done);
	}
	return IRQ_HANDLED;
}

/* chip id: 7 byte "0xfc" read, id = reply bytes 2..5 */
static int sif_probe_id(struct tran_fp_dev *dev, u8 *id)
{
	u8 buf[7] = { 0xfc, 0, 0, 0, 0, 0, 0 };

	tran_fp_reset_sensor(dev, 5000, 3000);
	tran_fp_spi_transfer(dev, buf, buf, 7);
	TFP_DBG("sif_spi_transfer rx_test fp id:%#2x %#2x %#2x %#2x\n", buf[1], buf[2], buf[3], buf[5]);
	id[0] = buf[2];
	id[1] = buf[3];
	id[2] = buf[4];
	id[3] = buf[5];
	return 0;
}

static void silfp_pwdn(struct tran_fp_dev *dev, u8 mode)
{
	pr_debug("silfp_pwdn enter, port=%d\n", dev->reset_gpio);
	if (mode == 2) {
		tran_fp_power_onoff(dev, false);
		tran_fp_power_init(dev, false);
		msleep(200);
		tran_fp_power_init(dev, true);
		tran_fp_power_onoff(dev, true);
	}
	pinctrl_select_state(dev->pinctrl, dev->reset_low);
	if (dev->flash_cs_mode)
		pinctrl_select_state(dev->pinctrl, dev->reset_high);
	if (mode == 1) {
		tran_fp_power_onoff(dev, false);
		tran_fp_power_init(dev, false);
	}
}

static int sif_fb_notifier(struct notifier_block *nb, unsigned long event, void *data)
{
	struct tran_fp_dev *dev = container_of(nb, struct tran_fp_dev, fb_nb);
	struct fb_event *ev = data;
	int blank;

	if (event != FB_EVENT_BLANK)
		return 0;
	blank = *(int *)ev->data;
	pr_debug("sif_fb_notifier_callback enter, blank=0x%x\n", blank);
	if (blank == FB_BLANK_POWERDOWN) {
		dev->scr_off = 1;
		tran_netlink_send(dev, TRAN_FP_NL_SCREEN_OFF);
	} else if (blank == FB_BLANK_UNBLANK) {
		dev->scr_off = 0;
		tran_netlink_send(dev, TRAN_FP_NL_SCREEN_ON);
	}
	return 0;
}

/* nav code -> key code; kmap from userspace overrides */
static int silfp_keyevent(struct tran_fp_dev *dev, u32 *ev)
{
	static const u16 std_keys[] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_ENTER, KEY_MENU, KEY_BACK };
	u32 code = ev[0], val = ev[1];
	u16 key;

	if (!dev->input) {
		pr_err("silfp_keyevent invalid input device\n");
		return -1;
	}
	if (code - 1 < 9) {
		if (code == 8) {
			val = 1;
			code = 5;
		} else if (code == 9) {
			val = 0;
			code = 5;
		}
		if (dev->sl_keymap[code - 1] || 1) {
			key = dev->sl_keymap[code - 1];
			if (key) {
				if (val == 2) {
					input_event(dev->input, EV_KEY, key, 1);
					input_event(dev->input, EV_SYN, 0, 0);
					input_event(dev->input, EV_KEY, key, 0);
					input_event(dev->input, EV_SYN, 0, 0);
					return 0;
				}
				input_event(dev->input, EV_KEY, key, val != 0);
				input_event(dev->input, EV_SYN, 0, 0);
				return 0;
			}
		}
	}
	if (ev[0] - 1 < 7) {
		key = std_keys[ev[0] - 1];
		if (ev[1] == 2) {
			input_event(dev->input, EV_KEY, key, 1);
			input_event(dev->input, EV_SYN, 0, 0);
			input_event(dev->input, EV_KEY, key, 0);
		} else {
			input_event(dev->input, EV_KEY, key, ev[1] != 0);
		}
		input_event(dev->input, EV_SYN, 0, 0);
		return 0;
	}
	pr_info("silfp_keyevent unregister custom-key %d\n", ev[0]);
	input_event(dev->input, EV_KEY, ev[0], ev[1] != 0);
	input_event(dev->input, EV_SYN, 0, 0);
	return 0;
}

static int silfp_proc_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%s\n", sifp_proc_name);
	return 0;
}

static int silfp_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, silfp_proc_show, NULL);
}

static const struct proc_ops silfp_proc_ops = {
	.proc_open	= silfp_proc_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int silfp_proc_create_node(struct tran_fp_dev *dev)
{
	if (!dev->sl_proc) {
		/* replaces the generic /proc/fp_id made at probe */
		if (dev->proc_fp_id) {
			proc_remove(dev->proc_fp_id);
			dev->proc_fp_id = NULL;
		}
		dev->sl_proc = proc_create("fp_id", 0666, NULL, &silfp_proc_ops);
		if (!dev->sl_proc) {
			pr_err("Create entry fp_id under /proc/ error!\n");
			return -ENOMEM;
		}
	}
	return 0;
}

static int sif_irq_init(struct tran_fp_dev *dev)
{
	INIT_WORK(&dev->irq_work, silfp_work_func);
	init_completion(&dev->irq_done);
	dev->sl_ws = wakeup_source_register(NULL, "silfp");
	atomic_set(&dev->sl_users, 0);
	return 0;
}

static int sif_proc_init(struct tran_fp_dev *dev)
{
	dev->sl_proc = NULL;
	return 0;
}

static void sif_proc_deinit(struct tran_fp_dev *dev)
{
	if (dev->sl_proc) {
		remove_proc_entry("fp_id", NULL);
		dev->sl_proc = NULL;
	}
}

static long silead_ioctl(struct tran_fp_dev *dev, unsigned int cmd, unsigned long arg)
{
	u8 b;
	long ret;

	switch (cmd) {
	case SIFP_IOC_GET_VER:
		TFP_DBG("silead get version\n");
		return put_val(arg, "v0.3.0", 7);
	case SIFP_IOC_INIT:
		TFP_DBG("silead chip init command\n");
		if (atomic_read(&dev->sl_users)) {
			atomic_inc(&dev->sl_users);
			pr_debug("dev already init(%d).\n", atomic_read(&dev->sl_users));
			return -EFAULT;
		}
		dev->flash_cs_mode = 0;
		if (!dev->power_on) {
			tran_fp_power_init(dev, true);
			tran_fp_power_onoff(dev, true);
		}
		ret = request_irq(dev->irq, silfp_irq_handler, IRQF_TRIGGER_RISING, "silfp", dev);
		if (ret < 0) {
			pr_err("Failed to request_irq (%d), retval = %ld\n", dev->irq, ret);
			return -ENODEV;
		}
		tran_fp_irq_installed = 1;
		ret = irq_set_irq_wake(dev->irq, 1);
		if (ret < 0) {
			pr_err("enable_irq_wake failed , retval = %ld\n", ret);
			free_irq(dev->irq, dev);
			return ret;
		}
		dev->irq_enabled = true;
		tran_fp_disable_irq(dev);
		if (!dev->input) {
			ret = tran_fp_input_init_dev(dev);
			if (ret) {
				pr_err("Filed to init input, retval = %ld\n", ret);
				return ret;
			}
		}
		atomic_set(&dev->sl_users, 1);
		sifp_init_blob[0x1a] = 0x00;
		sifp_init_blob[0x1b] = 0x10;
		if (dev->sl_init_a) {
			sifp_init_blob[0x19] = dev->sl_init_a;
			*(u16 *)&sifp_init_blob[0x1a] = (dev->sl_init_b & 0xfff) | 0x1000;
			*(u32 *)&sifp_init_blob[0x1c] = dev->sl_init_c;
		}
		ret = put_val(arg, sifp_init_blob, sizeof(sifp_init_blob));
		TFP_DBG("silead chip init success\n");
		return ret;
	case SIFP_IOC_DEINIT:
		TFP_DBG("silead chip deinit command\n");
		if (atomic_read(&dev->sl_users)) {
			atomic_dec(&dev->sl_users);
			if (!atomic_read(&dev->sl_users)) {
				pr_debug("no more users, free GPIOs\n");
				if (!dev->flash_cs_mode) {
					tran_fp_disable_irq(dev);
					free_irq(dev->irq, dev);
					dev->flash_cs_mode = 1;
				}
				if (dev->input) {
					input_unregister_device(dev->input);
					dev->input = NULL;
				}
				if (dev->power_on) {
					tran_fp_power_onoff(dev, false);
					tran_fp_power_init(dev, false);
				}
				if (dev->sl_proc) {
					remove_proc_entry("fp_id", NULL);
					dev->sl_proc = NULL;
				}
			}
			tran_netlink_send(dev, TRAN_FP_NL_REMOVE);
		}
		TFP_DBG("silead chip deinit success\n");
		return 0;
	case SIFP_IOC_RESET: {
		unsigned int d = 2, hold, post;

		if (arg) {
			ret = get_val(&b, arg, 1);
			if (ret)
				return ret;
			d = b;
		}
		TFP_DBG("silead chip reset, delay = %d on start\n", d);
		if (!dev->power_on) {
			tran_fp_power_init(dev, true);
			tran_fp_power_onoff(dev, true);
		}
		dev->reset_in_progress = 1;
		if (!dev->irq_enabled && !dev->flash_cs_mode) {
			tran_fp_enable_irq(dev);
			hold = d ? d * 1000 : 5000;
			post = d ? d * 1000 : 3000;
			tran_fp_reset_sensor(dev, hold, post);
			tran_fp_disable_irq(dev);
		} else {
			hold = d ? d * 1000 : 5000;
			post = d ? d * 1000 : 3000;
			tran_fp_reset_sensor(dev, hold, post);
		}
		dev->reset_in_progress = 0;
		return 0;
	}
	case SIFP_IOC_ENABLE_IRQ:
		TFP_DBG("silead enable irq\n");
		tran_fp_enable_irq(dev);
		return 0;
	case SIFP_IOC_DISABLE_IRQ:
		TFP_DBG("silead disable irq\n");
		tran_fp_disable_irq(dev);
		return 0;
	case SIFP_IOC_WAIT_IRQ:
		TFP_DBG("silead wait irq\n");
		wait_for_completion(&dev->irq_done);
		return 0;
	case SIFP_IOC_CLEAR_IRQ:
		TFP_DBG("silead clear irq\n");
		reinit_completion(&dev->irq_done);
		return 0;
	case SIFP_IOC_IRQ_STATUS:
		TFP_DBG("silead irq status\n");
		b = dev->irq_gpio ? gpio_get_value(dev->irq_gpio) : 0;
		return put_val(arg, &b, 1);
	case SIFP_IOC_SCR_STATUS:
		TFP_DBG("silead screen status\n");
		b = dev->scr_off == 0;
		if (!arg) {
			tran_netlink_send(dev, b ? TRAN_FP_NL_SCREEN_ON : TRAN_FP_NL_SCREEN_OFF);
			return 0;
		}
		return put_val(arg, &b, 1);
	case SIFP_IOC_PKG_SIZE:
		TFP_DBG("silead package size\n");
		b = 1;
		return arg ? put_val(arg, &b, 1) : 0;
	case SIFP_IOC_DEBUG_LEVEL:
		TFP_DBG("silead debug level\n");
		if (!arg)
			return 0;
		ret = get_val(&b, arg, 1);
		if (ret)
			return ret;
		if (b > 3)
			return -EFAULT;
		pr_debug("silead debug level %d-->%d\n", sifp_debug_level, b);
		ret = put_val(arg, &sifp_debug_level, 1);
		sifp_debug_level = b;
		return ret;
	case SIFP_IOC_PWR_ON:
		tran_fp_power_init(dev, true);
		tran_fp_power_onoff(dev, true);
		return 0;
	case SIFP_IOC_PWR_OFF:
		tran_fp_power_onoff(dev, false);
		tran_fp_power_init(dev, false);
		return 0;
	case SIFP_IOC_ENABLE_CLK:
		TFP_DBG("silead enable clk\n");
		return tran_fp_open_clock(dev);
	case SIFP_IOC_DISABLE_CLK:
		TFP_DBG("silead disable clk\n");
		return tran_fp_close_clock(dev);
	case SIFP_IOC_WAKELOCK:
		b = 0;
		if (arg) {
			ret = get_val(&b, arg, 1);
			if (ret) {
				pr_err("silead [SIFP_IOC_WAKELOCK] copy_from fail\n");
				return ret;
			}
			if (!b)
				__pm_relax(dev->sl_ws);
			else
				pm_wakeup_ws_event(dev->sl_ws, 2500, false);
		}
		return 0;
	case SIFP_IOC_PWDN:
		TFP_DBG("silead power down\n");
		b = 0;
		if (arg) {
			ret = get_val(&b, arg, 1);
			if (ret) {
				pr_err("silead [SIFP_IOC_PWDN] copy_from fail\n");
				return ret;
			}
		}
		silfp_pwdn(dev, b);
		return 0;
	case SIFP_IOC_SET_FEATURE:
		TFP_DBG("silead set feature\n");
		b = 0;
		if (arg) {
			ret = get_val(&b, arg, 1);
			if (ret) {
				pr_err("silead [SIFP_IOC_SET_FEATURE] copy_from fail\n");
				return ret;
			}
			if (b == 1) {
				TFP_DBG("silead set feature flash cs\n");
				tran_fp_disable_irq(dev);
				free_irq(dev->irq, dev);
				pinctrl_select_state(dev->pinctrl, dev->reset_low);
				dev->flash_cs_mode = 1;
			}
		}
		return 0;
	case SIFP_IOC_SET_KMAP: {
		u16 km[9];
		int i;

		TFP_DBG("silead set kmap\n");
		if (!arg)
			return -EFAULT;
		ret = get_val(km, arg, 0x12);
		if (ret) {
			pr_err("silead [IOC_SET_KMAP] copy_from fail\n");
			return ret;
		}
		memcpy(dev->sl_keymap, km, sizeof(km));
		if (dev->input)
			input_unregister_device(dev->input);
		dev->input = NULL;
		ret = tran_fp_input_init_dev(dev);
		if (ret)
			return -ENODEV;
		for (i = 0; i < 9; i++)
			if (km[i])
				input_set_capability(dev->input, EV_KEY, km[i]);
		return 0;
	}
	case SIFP_IOC_PROC_NODE:
		TFP_DBG("silead proc node\n");
		if (!arg)
			return 0;
		ret = get_val(sifp_proc_name, arg, 0x20);
		if (ret) {
			pr_err("silead [SIFP_IOC_PROC_NODE] copy_from fail\n");
			return ret;
		}
		ret = silfp_proc_create_node(dev);
		if (ret)
			pr_err("silfp_proc_create_node failed! retval = %ld\n", ret);
		return ret;
	}
	return -ENOIOCTLCMD;
}

static const struct tran_fp_vendor_ops silead_ops = {
	.name = "silead_fp",
	.irq_init = sif_irq_init,
	.proc_init = sif_proc_init,
	.proc_deinit = sif_proc_deinit,
	.fb_notifier = sif_fb_notifier,
	.ioctl = silead_ioctl,
	.hold_us = { 5000, 3000 },
};

/* ===================================================================== */
/* Chipone (fpsensor)                                                      */
/* ===================================================================== */

#define FPS_IOC_INIT		0xc004f000
#define FPS_IOC_EXIT		0xc004f001
#define FPS_IOC_RESET		0xc004f002
#define FPS_IOC_ENABLE_IRQ	0xc004f003
#define FPS_IOC_DISABLE_IRQ	0xc004f004
#define FPS_IOC_GET_INT_VAL	0xc004f005
#define FPS_IOC_DISABLE_SPI_CLK	0xc004f006
#define FPS_IOC_ENABLE_SPI_CLK	0xc004f007
#define FPS_IOC_ENABLE_POWER	0xc004f008
#define FPS_IOC_DISABLE_POWER	0xc004f009
#define FPS_IOC_REMOVE		0xc004f00c
#define FPS_IOC_CANCEL_WAIT	0xc004f00d
#define FPS_IOC_GET_FP_STATUS	0xc004f013
#define FPS_IOC_ENABLE_REPORT_BLANKON	0xc004f015

static irqreturn_t fpsensor_irq(int irq, void *data)
{
	struct tran_fp_dev *dev = data;

	smp_wmb();
	pm_wakeup_ws_event(dev->wakelock, 250, false);
	dev->irq_event = 1;
	wake_up_interruptible(&dev->wq_irq_return);
	return IRQ_HANDLED;
}

/* two attempts to read the id registers: 0x5508 then 0x00 (7 bytes) */
static int cf_probe_id(struct tran_fp_dev *dev, u8 *id)
{
	u8 tx[8], rx[8];
	int try, ret;

	tran_fp_reset_sensor(dev, 1000, 2000);
	for (try = 0; try < 2; try++) {
		memset(tx, 0, sizeof(tx));
		memset(rx, 0, sizeof(rx));
		tx[0] = 0x08;
		tx[1] = 0x55;
		ret = tran_fp_spi_transfer(dev, tx, rx, 6);
		if (ret) {
			pr_err("chipone SPI transfer failed\n");
			continue;
		}
		memset(tx, 0, sizeof(tx));
		memset(rx, 0, sizeof(rx));
		ret = tran_fp_spi_transfer(dev, tx, rx, 7);
		if (ret) {
			pr_err("chipone SPI transfer failed\n");
			continue;
		}
		TFP_DBG("fpsensor FINGERPRINT CHIPID is ICNT%2x%2x , trytimes = %d\n", rx[1], rx[2], try);
		if (rx[1] - 0x71 <= 2) {
			TFP_DBG("fpsensor get chipid success!\n");
			break;
		}
	}
	memcpy(id, rx, 8);
	return 0;
}

static int cf_fb_notifier(struct notifier_block *nb, unsigned long event, void *data)
{
	struct tran_fp_dev *dev = container_of(nb, struct tran_fp_dev, fb_nb);
	struct fb_event *ev = data;
	int blank;

	pr_debug("cf_fb_notifier_callback enter. event : 0x%lx\n", event);
	if (event != FB_EVENT_BLANK)
		return 0;
	blank = *(int *)ev->data;
	if (blank == FB_BLANK_POWERDOWN) {
		TFP_DBG("lcd off notify\n");
		dev->fps_screen_on = false;
	} else if (blank == FB_BLANK_UNBLANK) {
		TFP_DBG("lcd on notify\n");
		dev->fps_screen_on = true;
		if (dev->fps_blankon) {
			dev->irq_event = 2;
			wake_up_interruptible(&dev->wq_irq_return);
		}
	} else {
		TFP_DBG("other notifier, ignore\n");
	}
	return 0;
}

static int cf_irq_init(struct tran_fp_dev *dev)
{
	return 0;
}

static long fpsensor_ioctl(struct tran_fp_dev *dev, unsigned int cmd, unsigned long arg)
{
	int v;
	long ret;

	switch (cmd) {
	case FPS_IOC_INIT:
		TFP_DBG("fpsensor init started======\n");
		ret = request_irq(dev->irq, fpsensor_irq, IRQF_TRIGGER_RISING, "fpsensor", dev);
		if (ret) {
			pr_err("irq thread request failed , retval =%ld\n", ret);
			return ret;
		}
		TFP_DBG("irq thread request success!\n");
		tran_fp_irq_installed = 1;
		ret = irq_set_irq_wake(dev->irq, 1);
		if (ret < 0) {
			pr_err("enable_irq_wake failed , retval = %ld\n", ret);
			free_irq(dev->irq, dev);
			return ret;
		}
		TFP_DBG("enable_irq_wake successful======\n");
		dev->irq_enabled = true;
		dev->fps_inited = true;
		tran_fp_open_clock(dev);
		tran_fp_disable_irq(dev);
		TFP_DBG("fpsensor init finished======\n");
		return 0;
	case FPS_IOC_EXIT:
		TFP_DBG("fpsensor exit started======\n");
		tran_fp_disable_irq(dev);
		tran_fp_close_clock(dev);
		if (dev->irq && tran_fp_irq_installed == 1) {
			free_irq(dev->irq, dev);
			dev->irq_enabled = false;
			tran_fp_irq_installed = 0;
		}
		dev->fps_inited = false;
		TFP_DBG("fpsensor exit finished======\n");
		return 0;
	case FPS_IOC_RESET:
		TFP_DBG("fpsensor chip reset command\n");
		tran_fp_reset_sensor(dev, dev->vops->hold_us[0], dev->vops->hold_us[1]);
		return 0;
	case FPS_IOC_ENABLE_IRQ:
		TFP_DBG("fpsensor chip ENable IRQ command\n");
		tran_fp_enable_irq(dev);
		return 0;
	case FPS_IOC_DISABLE_IRQ:
		TFP_DBG("fpsensor chip disable IRQ command\n");
		tran_fp_disable_irq(dev);
		return 0;
	case FPS_IOC_GET_INT_VAL:
		TFP_DBG("fpsensor get int val command\n");
		v = gpio_get_value(dev->irq_gpio);
		return put_val(arg, &v, 4);
	case FPS_IOC_DISABLE_SPI_CLK:
		TFP_DBG("fpsensor DISABLE_SPI_CLK ======\n");
		return tran_fp_close_clock(dev);
	case FPS_IOC_ENABLE_SPI_CLK:
		TFP_DBG("fpsensor ENABLE_SPI_CLK ======\n");
		return tran_fp_open_clock(dev);
	case FPS_IOC_ENABLE_POWER:
		TFP_DBG("FPSENSOR_IOC_ENABLE_POWER ======\n");
		return 0;
	case FPS_IOC_DISABLE_POWER:
		TFP_DBG("FPSENSOR_IOC_DISABLE_POWER ======\n");
		return 0;
	case FPS_IOC_REMOVE:
		TFP_DBG("FPSENSOR_IOC_REMOVE ======\n");
		tran_fp_disable_irq(dev);
		if (dev->irq && tran_fp_irq_installed == 1) {
			free_irq(dev->irq, dev);
			dev->irq_enabled = false;
		}
		dev->fps_inited = false;
		misc_deregister(&dev->misc);
		if (dev->fb_registered) {
			fb_unregister_client(&dev->fb_nb);
			dev->fb_registered = false;
		}
		dev->fps_removed = 1;
		TFP_DBG("fpsensor remove finished\n");
		return 0;
	case FPS_IOC_CANCEL_WAIT:
		TFP_DBG("FPSENSOR CANCEL WAIT\n");
		dev->cancel_wait = 1;
		wake_up_interruptible(&dev->wq_irq_return);
		return 0;
	case FPS_IOC_GET_FP_STATUS:
		v = dev->fps_screen_on;
		TFP_DBG("FPSENSOR_IOC_GET_FP_STATUS  %d \n", v);
		return put_val(arg, &v, 4);
	case FPS_IOC_ENABLE_REPORT_BLANKON:
		TFP_DBG("FPSENSOR_IOC_ENABLE_REPORT_BLANKON \n");
		ret = get_val(&v, arg, 4);
		if (ret)
			return ret;
		dev->fps_blankon = v;
		pr_debug("FPSENSOR_IOC_ENABLE_REPORT_BLANKON: %d\n", v);
		return 0;
	}
	return -ENOIOCTLCMD;
}

static int cf_proc_show(struct seq_file *m, void *v)
{
	return 0;
}

static int cf_proc_open(struct inode *inode, struct file *file)
{
	pr_info("fpsensordevinfo_proc_open inode:%p,file:%p\n", inode, file);
	return single_open(file, cf_proc_show, NULL);
}

static const struct proc_ops cf_proc_ops = {
	.proc_open	= cf_proc_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static struct proc_dir_entry *cf_proc;

static int cf_proc_init(struct tran_fp_dev *dev)
{
	cf_proc = proc_create("fpsensor", 0, NULL, &cf_proc_ops);
	if (!cf_proc) {
		pr_err("proc node create failed\n");
		return -2;
	}
	return 0;
}

static void cf_proc_deinit(struct tran_fp_dev *dev)
{
	if (cf_proc)
		proc_remove(cf_proc);
	cf_proc = NULL;
}

static const struct tran_fp_vendor_ops chipone_ops = {
	.name = "fpsensor",
	.irq_init = cf_irq_init,
	.proc_init = cf_proc_init,
	.proc_deinit = cf_proc_deinit,
	.fb_notifier = cf_fb_notifier,
	.ioctl = fpsensor_ioctl,
	.hold_us = { 1000, 2000 },
};

/* ===================================================================== */
/* CDFinger                                                                */
/* ===================================================================== */

#define CDF_RELEASE_WAKELOCK	0xfb05
#define CDF_CHECK_INTERRUPT	0xfb06
#define CDF_POWERDOWN		0xfb0b
#define CDF_ENABLE_IRQ		0xfb0c
#define CDF_DISABLE_IRQ		0xfb0d
#define CDF_GET_STATUS		0xfb0f
#define CDF_POLL_TRIGGER	0xfb1f
#define CDF_INIT		0x4001fb00
#define CDF_GETIMAGE		0x4001fb01
#define CDF_INIT_INT_MODE	0x4001fb02
#define CDF_INIT_KEYMODE	0x4001fb03
#define CDF_INIT_FINGERUPMODE	0x4001fb04
#define CDF_SET_SPI_SPEED	0x4001fb07
#define CDF_REPORT_KEY_LEGACY	0x4001fb0a
#define CDF_HW_RESET		0x4001fb0e
#define CDF_DISABLE_CLK		0x4001fb10
#define CDF_WAKE_LOCK		0x4001fb1a
#define CDF_ENABLE_CLK		0x4001fb1e
#define CDF_NEW_KEYMODE		0x4001fb25
#define CDF_REPORT_KEY		0x4008fb13

static DECLARE_WAIT_QUEUE_HEAD(cdf_waitq);	/* stock global @0xffffff800997eb30 */

static void cdfinger_async_report(struct tran_fp_dev *dev)
{
	pr_debug("cdfinger_async_Report enter\n");
	kill_fasync(&dev->cdf_async, SIGIO, POLL_IN);
	pr_debug("cdfinger_async_Report exit\n");
}

static void int_timer_handle(struct timer_list *t)
{
	struct tran_fp_dev *dev = container_of(t, struct tran_fp_dev, cdf_timer);
	int mode;

	pr_debug("int_timer_handle enter\n");
	mode = dev->cdf_int_mode;
	if (mode == 4 && dev->cdf_key_state == 1) {
		input_event(dev->input, EV_KEY, 0xc6, 0);
		input_event(dev->input, EV_SYN, 0, 0);
		mode = dev->cdf_int_mode;
		dev->cdf_key_state = 0;
	}
	if (mode == 8) {
		dev->cdf_int_enabled = 0;
		cdfinger_async_report(dev);
	}
	pr_debug("int_timer_handle exit\n");
}

static irqreturn_t cdfinger_interrupt_handler(int irq, void *data)
{
	struct tran_fp_dev *dev = data;

	if (dev->cdf_int_enabled == 1) {
		mod_timer(&dev->cdf_timer, jiffies + 25);
		dev->cdf_irq_flag = 1;
		wake_up_interruptible(&cdf_waitq);
	}
	return IRQ_HANDLED;
}

static int cdfinger_thread_func(void *data)
{
	struct tran_fp_dev *dev = data;

	do {
		wait_event_interruptible(cdf_waitq, dev->cdf_irq_flag || kthread_should_stop());
		pr_info("cdfinger:thread wakeup\n");
		dev->cdf_irq_flag = 0;
		pm_wakeup_ws_event(dev->wakelock, jiffies_to_msecs(250), false);
		if (dev->cdf_int_mode == 4) {
			if (dev->cdf_key_state == 0) {
				input_event(dev->input, EV_KEY, 0xc6, 1);
				input_event(dev->input, EV_SYN, 0, 0);
				dev->cdf_key_state = 1;
			}
		} else if (dev->cdf_int_mode == 2) {
			dev->cdf_int_enabled = 0;
			dev->cdf_poll_flag = 1;
			wake_up_interruptible(&dev->wq_irq_return);
			cdfinger_async_report(dev);
			timer_delete_sync(&dev->cdf_timer);
		}
	} while (!kthread_should_stop());
	pr_debug("thread exit\n");
	return -1;
}

/* two probes: switch to work mode 0x18 and read id 0x66666674 */
static int cdf_probe_id(struct tran_fp_dev *dev, u8 *id)
{
	u8 mode = 0x18, work = 0;
	u8 buf[4] = { 0x74, 0x66, 0x66, 0x66 };

	tran_fp_reset_sensor(dev, 1000, 2000);
	tran_fp_spi_transfer(dev, &mode, &work, 1);
	udelay(1000);
	TFP_DBG("work mode(%#2x)\n", work);
	tran_fp_spi_transfer(dev, buf, buf, 4);
	TFP_DBG("rx_test fp id:%#2x %#2x %#2x %#2x\n", buf[0], buf[1], buf[2], buf[3]);
	if (work == 1)
		memcpy(id, buf, 4);
	return 0;
}

static int cdf_fb_notifier(struct notifier_block *nb, unsigned long event, void *data)
{
	struct tran_fp_dev *dev = container_of(nb, struct tran_fp_dev, fb_nb);
	struct fb_event *ev = data;
	int blank;

	if (event != FB_EVENT_BLANK)
		return 0;
	blank = *(int *)ev->data;
	if (blank == FB_BLANK_POWERDOWN) {
		pr_info("==FB_BLANK_POWERDOWN==\n");
		mutex_lock(&dev->buf_lock);
		dev->cdf_status = 0;
	} else if (blank == FB_BLANK_UNBLANK) {
		pr_info("==FB_BLANK_UNBLANK==\n");
		mutex_lock(&dev->buf_lock);
		dev->cdf_status = 1;
	} else {
		return 0;
	}
	if (dev->cdf_new_keymode == 0) {
		dev->cdf_poll_flag = 1;
		wake_up_interruptible(&dev->wq_irq_return);
		cdfinger_async_report(dev);
	}
	mutex_unlock(&dev->buf_lock);
	return 0;
}

static int cdf_irq_init(struct tran_fp_dev *dev)
{
	int ret;

	pr_info("g_tran_fp_datap->irq = %d\n", dev->irq);
	timer_setup(&dev->cdf_timer, int_timer_handle, 0);
	ret = request_irq(dev->irq, cdfinger_interrupt_handler, IRQF_TRIGGER_RISING, "cdfinger-irq", dev);
	if (ret) {
		pr_err("request_irq failed ret = %d\n", ret);
		return ret;
	}
	tran_fp_irq_installed = 1;
	ret = irq_set_irq_wake(dev->irq, 1);
	if (ret < 0) {
		pr_err("enable_irq_wake failed , ret = %d\n", ret);
		if (dev->irq && tran_fp_irq_installed == 1) {
			free_irq(dev->irq, dev);
			tran_fp_irq_installed = 0;
		}
	}
	dev->cdf_thread = kthread_run(cdfinger_thread_func, dev, "finger_thread");
	if (IS_ERR(dev->cdf_thread)) {
		pr_err("kthread_run is failed\n");
		dev->cdf_thread = NULL;
	}
	return ret;
}

static void cdf_customize_input_init(struct tran_fp_dev *dev)
{
	struct input_dev *in = dev->input;

	/* KEY_F1..F4 style navigation keys, page keys and the finger key (198) */
	input_set_capability(in, EV_KEY, 198);
	input_set_capability(in, EV_KEY, 59);
	input_set_capability(in, EV_KEY, 60);
	input_set_capability(in, EV_KEY, 61);
	input_set_capability(in, EV_KEY, 62);
	input_set_capability(in, EV_KEY, KEY_PAGEUP);
	input_set_capability(in, EV_KEY, KEY_PAGEDOWN);
}

static int cdf_proc_init_stub(struct tran_fp_dev *dev)
{
	return 0;
}

static void cdf_proc_deinit_stub(struct tran_fp_dev *dev)
{
}

static void cdfinger_mode_init(struct tran_fp_dev *dev, int mode)
{
	pr_info("mode=0x%x\n", mode);
	dev->cdf_int_enabled = 1;
	dev->cdf_int_mode = mode;
}

static long cdfinger_ioctl(struct tran_fp_dev *dev, unsigned int cmd, unsigned long arg)
{
	u32 ev[2];
	long ret;

	switch (cmd) {
	case CDF_RELEASE_WAKELOCK:
		TFP_DBG("======CDFINGER_RELEASE_WAKELOCK======\n");
		pr_debug("cdfinger_release_wakelock enter\n");
		__pm_relax(dev->wakelock);
		return 0;
	case CDF_CHECK_INTERRUPT:
		TFP_DBG("======CDFINGER_CHECK_INTERRUPT======\n");
		return 0;
	case CDF_POWERDOWN:
		TFP_DBG("======CDFINGER_POWERDOWN======\n");
		return 0;
	case CDF_ENABLE_IRQ:
		TFP_DBG("======CDFINGER_ENABLE_IRQ======\n");
		tran_fp_enable_irq(dev);
		return 0;
	case CDF_DISABLE_IRQ:
		TFP_DBG("======CDFINGER_DISABLE_IRQ======\n");
		tran_fp_disable_irq(dev);
		return 0;
	case CDF_GET_STATUS:
		TFP_DBG("======CDFINGER_GET_STATUS======\n");
		return dev->cdf_status;
	case CDF_POLL_TRIGGER:
		TFP_DBG("======CDFINGER_POLL_TRIGGER======\n");
		dev->cdf_poll_flag = 2;
		wake_up_interruptible(&dev->wq_irq_return);
		return 0;
	case CDF_INIT:
		TFP_DBG("======CDFINGER_INIT======\n");
		return 0;
	case CDF_GETIMAGE:
		TFP_DBG("======CDFINGER_GETIMAGE======\n");
		return 0;
	case CDF_INIT_INT_MODE:
		TFP_DBG("======CDFINGER_INITERRUPT_MODE======\n");
		dev->cdf_poll_flag = 0;
		dev->cdf_new_keymode = 1;
		tran_fp_reset_sensor(dev, 2000, 2000);
		cdfinger_mode_init(dev, 2);
		return 0;
	case CDF_INIT_KEYMODE:
		TFP_DBG("======CDFINGER_INITERRUPT_KEYMODE======\n");
		cdfinger_mode_init(dev, 4);
		return 0;
	case CDF_INIT_FINGERUPMODE:
		TFP_DBG("======CDFINGER_INITERRUPT_FINGERUPMODE======\n");
		cdfinger_mode_init(dev, 8);
		return 0;
	case CDF_NEW_KEYMODE:
		TFP_DBG("======CDFINGER_NEW_KEYMODE======\n");
		dev->cdf_new_keymode = 0;
		cdfinger_mode_init(dev, 2);
		return 0;
	case CDF_SET_SPI_SPEED:
		TFP_DBG("======CDFINGER_SET_SPI_SPEED======\n");
		return 0;
	case CDF_REPORT_KEY_LEGACY:
		TFP_DBG("======CDFINGER_REPORT_KEY_LEGACY======\n");
		input_event(dev->input, EV_KEY, 0xc6, arg != 0);
		input_event(dev->input, EV_SYN, 0, 0);
		return 0;
	case CDF_HW_RESET:
		TFP_DBG("======CCDFINGER_HW_RESET======\n");
		tran_fp_reset_sensor(dev, arg * 1000, arg * 1000);
		return 0;
	case CDF_DISABLE_CLK:
	case CDF_ENABLE_CLK:
		if (arg == 0) {
			TFP_DBG("======CDFINGER_DISABLE_CLK======\n");
			return tran_fp_close_clock(dev);
		}
		if (arg == 1) {
			TFP_DBG("======CDFINGER_ENABLE_CLK======\n");
			return tran_fp_open_clock(dev);
		}
		return 0;
	case CDF_WAKE_LOCK:
		TFP_DBG("======CDFINGER_WAKE_LOCK======\n");
		pr_debug("cdfinger_wake_lock enter----------\n");
		if (arg == 0) {
			__pm_relax(dev->wakelock);
			pm_wakeup_ws_event(dev->wakelock, jiffies_to_msecs(250), false);
		} else {
			__pm_stay_awake(dev->wakelock);
		}
		return 0;
	case CDF_REPORT_KEY:
		TFP_DBG("======CDFINGER_REPORT_KEY======\n");
		ret = get_val(ev, arg, 8);
		if (ret)
			return ret;
		/* navigation: translate 0x67..0x6c (arrows etc.) and the finger key 0xc6 -> 0x10 */
		if (ev[0] == 0xc6)
			ev[0] = 0x10;
		if (dev->input)
			tran_fp_report_key_nav_event(dev->input, ev);
		return 0;
	}
	return -ENOIOCTLCMD;
}

static const struct tran_fp_vendor_ops cdfinger_ops = {
	.name = "fpsdev0",
	.irq_init = cdf_irq_init,
	.proc_init = cdf_proc_init_stub,
	.proc_deinit = cdf_proc_deinit_stub,
	.fb_notifier = cdf_fb_notifier,
	.customize_input_init = cdf_customize_input_init,
	.ioctl = cdfinger_ioctl,
	.hold_us = { 1000, 2000 },
};

int tran_fp_vendors_init(void)
{
	tran_fp_register_vendor(TRAN_FP_SILEAD, &silead_ops, sif_probe_id);
	tran_fp_register_vendor(TRAN_FP_FPSENSOR, &chipone_ops, cf_probe_id);
	tran_fp_register_vendor(TRAN_FP_CDFINGER, &cdfinger_ops, cdf_probe_id);
	return 0;
}

void tran_fp_vendors_exit(void)
{
	tran_fp_unregister_vendor(TRAN_FP_SILEAD);
	tran_fp_unregister_vendor(TRAN_FP_FPSENSOR);
	tran_fp_unregister_vendor(TRAN_FP_CDFINGER);
}
