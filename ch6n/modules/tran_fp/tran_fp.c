// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion "tran_fp": common fingerprint sensor framework.
 *
 * Reconstructed from the CH6n (Tecno Camon 18) 4.14.186 stock kernel
 * (tran_fp_* at ffffff8008b0a020..ffffff8008b0c8e8, tran_get_fp_sensor_chip_id
 * ffffff8008b0a904, tran_netlink_* ffffff8008b0ba44).
 *
 * The board carries one of nine SPI sensors. The framework owns the SPI slave,
 * power (regulator "vmch"), reset/irq GPIOs, the input device ("tran-keys"),
 * the netlink channel to the HAL and the char device /dev/<vendor name>.
 * At probe it reads the sensor ID registers and selects the vendor sub-driver
 * (goodix_fp, sunwave_fp, silead_fp, fpc_fp, focaltech_fp, ...), which registers
 * with tran_fp_register_vendor().
 *
 * ioctl (magic 0x73/0x67/0x6b, see tran_fp_ioctl()):  0x6701 deinit, 0x6707/0x6708
 * power on/off, 0x730c disable irq, 0x7307/0x7308 power+clock on/off, 0x7311
 * release, 0x7340 set user value, 0x7350 reset high/low, ...
 */
#undef pr_fmt
#define pr_fmt(fmt) "tran_fp: " fmt

#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/spi/spi.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/of_irq.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/regulator/consumer.h>
#include <linux/pinctrl/consumer.h>
#include <linux/delay.h>
#include <linux/input.h>
#include <linux/fb.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/poll.h>
#include <linux/uaccess.h>
#include <linux/pm_wakeup.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include "tran_fp.h"

#define TRAN_FP_DRV_VERSION	"V1.01.04"

/* ioctl numbers handled by the framework itself */
#define TRAN_FP_IOC_DEINIT	0x6701
#define TRAN_FP_IOC_PWR_ON	0x6707
#define TRAN_FP_IOC_PWR_OFF	0x6708
#define TRAN_FP_IOC_DESTROY	0x670c
#define TRAN_FP_IOC_DISABLE_IRQ	0x730c
#define TRAN_FP_IOC_PWR_CLK_ON	0x7307
#define TRAN_FP_IOC_PWR_CLK_OFF	0x7308
#define TRAN_FP_IOC_RELEASE	0x7311
#define TRAN_FP_IOC_GET_STATE	0x730d
#define TRAN_FP_IOC_SET_VALUE	0x7340
#define TRAN_FP_IOC_RESET	0x7350
#define TRAN_FP_IOC_RESET_HIGH	0x6b06
#define TRAN_FP_IOC_RESET_LOW	0x6b07
#define TRAN_FP_IOC_KEY_EVENT	0x7330

int tran_fp_vendor_type = -1;		/* stock: global at 0xffffff800a12a118 */
EXPORT_SYMBOL(tran_fp_vendor_type);

static struct tran_fp_dev *tran_fp_dev;
static LIST_HEAD(tran_fp_device_list);
static DEFINE_MUTEX(tran_fp_device_list_lock);

static const struct tran_fp_vendor_ops *vendor_ops[TRAN_FP_MAX];
static int (*vendor_probe_id[TRAN_FP_MAX])(struct tran_fp_dev *, u8 *);

int tran_fp_register_vendor(int vendor, const struct tran_fp_vendor_ops *ops,
			    int (*probe_id)(struct tran_fp_dev *dev, u8 *id))
{
	if (vendor < 0 || vendor >= TRAN_FP_MAX)
		return -EINVAL;
	vendor_ops[vendor] = ops;
	vendor_probe_id[vendor] = probe_id;
	return 0;
}
EXPORT_SYMBOL(tran_fp_register_vendor);

void tran_fp_unregister_vendor(int vendor)
{
	if (vendor >= 0 && vendor < TRAN_FP_MAX) {
		vendor_ops[vendor] = NULL;
		vendor_probe_id[vendor] = NULL;
	}
}
EXPORT_SYMBOL(tran_fp_unregister_vendor);

/* ---------------------------------------------------------------- */
/* sensor identification (tran_get_fp_sensor_chip_id)                */
/* ---------------------------------------------------------------- */

/*
 * @id: the first 16 bytes returned by the vendor specific "read id"
 * transaction; returns the vendor (enum tran_fp_vendor) or -ENODEV.
 */
int tran_fp_identify(const u8 *id, int *vendor)
{
	u8 b0 = id[0], b1 = id[1], b2 = id[2], b3 = id[3];
	u8 b4 = id[4], b5 = id[5], b6 = id[6], b7 = id[7], b8 = id[8];
	u16 w67 = (b6 << 8) | b7;
	int v = -ENODEV;

	/* Goodix: 12 12 / xx xx 00 26 / 05 01 02 01 / 06 .. .. 25 */
	if ((b0 == 0x12 && b1 == 0x12) || (b2 == 0 && b3 == 0x26) ||
	    (b0 == 5 && b1 == 1 && b2 == 2 && b3 == 1) ||
	    (b0 == 6 && b3 == 0x25)) {
		v = TRAN_FP_GOODIX;
	} else if (b7 == 0x95 || (b7 == 'F' && b8 == 't')) {
		/* "FtSs" tag */
		v = TRAN_FP_FORTSENSE;
	} else if (b7 == 0x93 ||
		   (b2 == 'S' && b3 == 'u' && b4 == 'n' && b5 == 'W') ||
		   (b4 == 0x82 && b5 == '3') ||
		   (b7 == 'S' && b8 == 'u' && id[9] == 'n' && id[10] == 'W')) {
		v = TRAN_FP_SUNWAVE;
	} else if (b1 >= 0x71 && b1 <= 0x73) {
		v = TRAN_FP_FPSENSOR;
	} else if (w67 == 0x9462 || w67 == 0x95a8 || w67 == 0x9371) {
		v = TRAN_FP_FOCALTECH;
	} else if (*(const u32 *)id == 0x5e) {
		v = TRAN_FP_OXI;
	} else if (b3 == 'a' || b3 == 'r') {
		v = TRAN_FP_SILEAD;
	} else if (b3 == 0x16 || b3 == 0x35 || b3 == 'V' || b3 == 'd' ||
		   b3 == 0x80 || b3 == 0x86 || b3 == 0x88 || b3 == 0x98) {
		v = TRAN_FP_CDFINGER;
	} else if ((b0 == 0xaa) || (b1 == 0xaa)) {
		v = TRAN_FP_EGIS;
	} else if (!(b0 < 0x1d && ((1u << b0) & 0x13000000u))) {
		v = TRAN_FP_FPC;
	}
	if (v >= 0 && vendor)
		*vendor = v;
	return v >= 0 ? 0 : -ENODEV;
}
EXPORT_SYMBOL(tran_fp_identify);

static int tran_get_fp_sensor_chip_id(struct tran_fp_dev *dev)
{
	int i, tried = 0, vendor;
	u8 id[TRAN_FP_ID_LEN];

	for (i = 0; i < TRAN_FP_MAX; i++) {
		if (!vendor_probe_id[i])
			continue;
		tried++;
		memset(id, 0, sizeof(id));
		if (vendor_probe_id[i](dev, id))
			continue;
		if (!tran_fp_identify(id, &vendor) && vendor_ops[vendor]) {
			dev->vendor = vendor;
			dev->vops = vendor_ops[vendor];
			tran_fp_vendor_type = vendor;
			memcpy(dev->chip_id, id, sizeof(id));
			pr_info("%s: sensor vendor %s\n", __func__, dev->vops->name);
			return 0;
		}
	}
	pr_err("%s: no fingerprint sensor found (%d probes)\n", __func__, tried);
	return -ENODEV;
}

/* ---------------------------------------------------------------- */
/* resources                                                         */
/* ---------------------------------------------------------------- */

/*
 * CH6n builds neither CONFIG_TRAN_FP_POWER_CTRL_REGULATOR nor _GPIO: the
 * sensor rail is not under kernel control and both hooks are empty, as in
 * the stock kernel. The DT node has no vmch-supply.
 */
int tran_fp_power_init(struct tran_fp_dev *dev, bool on)
{
	return 0;
}

int tran_fp_power_onoff(struct tran_fp_dev *dev, bool on)
{
	return 0;
}
EXPORT_SYMBOL(tran_fp_power_onoff);

int tran_fp_reset_sensor(struct tran_fp_dev *dev, unsigned int hold_us, unsigned int post_us)
{
	int ret = 0;

	if (dev->pinctrl) {
		ret = pinctrl_select_state(dev->pinctrl, dev->reset_low);
		if (ret) {
			pr_err("%s: select reset low failed\n", __func__);
			return ret;
		}
	}
	udelay(hold_us);
	pr_info("%s: reset gpio %d = %d\n", __func__, dev->reset_gpio, gpio_get_value_cansleep(dev->reset_gpio));
	if (dev->pinctrl) {
		ret = pinctrl_select_state(dev->pinctrl, dev->reset_high);
		if (ret) {
			pr_err("%s: select reset high failed\n", __func__);
			return ret;
		}
	}
	if (post_us)
		udelay(post_us);
	pr_info("%s: reset gpio %d = %d\n", __func__, dev->reset_gpio, gpio_get_value_cansleep(dev->reset_gpio));
	return 0;
}
EXPORT_SYMBOL(tran_fp_reset_sensor);

int tran_fp_shutdown_sensor(struct tran_fp_dev *dev)
{
	int ret = 0;

	if (dev->pinctrl) {
		ret = pinctrl_select_state(dev->pinctrl, dev->reset_low);
		if (ret)
			pr_err("%s: select reset low failed\n", __func__);
	}
	udelay(2000);
	pr_info("%s: reset gpio %d = %d\n", __func__, dev->reset_gpio, gpio_get_value_cansleep(dev->reset_gpio));
	return ret;
}
EXPORT_SYMBOL(tran_fp_shutdown_sensor);

static void tran_fp_reset_gpio_high(struct tran_fp_dev *dev)
{
	pinctrl_select_state(dev->pinctrl, dev->reset_high);
	udelay(2000);
	pr_info("%s: reset gpio %d = %d\n", __func__, dev->reset_gpio, gpio_get_value_cansleep(dev->reset_gpio));
}

void tran_fp_enable_irq(struct tran_fp_dev *dev)
{
	if (dev->irq_enabled) {
		pr_info("%s: irq already enabled\n", __func__);
		return;
	}
	enable_irq(dev->irq);
	dev->irq_enabled = true;
	pr_info("%s: irq enabled\n", __func__);
}
EXPORT_SYMBOL(tran_fp_enable_irq);

void tran_fp_disable_irq(struct tran_fp_dev *dev)
{
	if (!dev->irq_enabled) {
		pr_info("%s: irq already disabled\n", __func__);
		return;
	}
	disable_irq_nosync(dev->irq);
	dev->irq_enabled = false;
	pr_info("%s: irq disabled\n", __func__);
}
EXPORT_SYMBOL(tran_fp_disable_irq);

/*
 * Stock tran_fp_spi_transfer(): one full-duplex transfer, 8 bit words, 5 us delay, 1 MHz
 * (the speed global @0x997ea30 = 1000000).  Used for the sensor id probes.
 */
int tran_fp_spi_transfer(struct tran_fp_dev *dev, void *tx, void *rx, unsigned int len)
{
	struct spi_transfer t = {
		.tx_buf = tx,
		.rx_buf = rx,
		.len = len,
		.bits_per_word = 8,
		.delay = { .value = 5, .unit = SPI_DELAY_UNIT_USECS },
		.speed_hz = 1000000,
	};
	struct spi_message m;

	spi_message_init(&m);
	spi_message_add_tail(&t, &m);
	return spi_sync(dev->spi, &m);
}
EXPORT_SYMBOL(tran_fp_spi_transfer);

static bool tran_fp_clk_on;

/* stock: mt_spi_enable/disable_master_clk(); the 6.18 spi-mt65xx keeps the clock under runtime PM */
int tran_fp_open_clock(struct tran_fp_dev *dev)
{
	if (!tran_fp_clk_on) {
		pm_runtime_get_sync(dev->spi->controller->dev.parent);
		tran_fp_clk_on = true;
	}
	return 0;
}
EXPORT_SYMBOL(tran_fp_open_clock);

int tran_fp_close_clock(struct tran_fp_dev *dev)
{
	if (tran_fp_clk_on) {
		pm_runtime_put(dev->spi->controller->dev.parent);
		tran_fp_clk_on = false;
	}
	return 0;
}
EXPORT_SYMBOL(tran_fp_close_clock);

static int tran_fp_parse_dts_file(struct tran_fp_dev *dev)
{
	struct device_node *np;
	struct device *d = &dev->spi->dev;
	u32 nl = 0;
	int ret;

	np = of_find_compatible_node(NULL, NULL, "tran_fp");
	if (!np) {
		pr_err("%s: no tran_fp node\n", __func__);
		return -EINVAL;
	}
	of_property_read_u32(np, "netlink-event", &nl);
	pr_info("%s: netlink-event %u\n", __func__, nl);

	dev->pinctrl = devm_pinctrl_get(d);
	if (IS_ERR(dev->pinctrl)) {
		pr_err("%s: pinctrl get failed\n", __func__);
		ret = PTR_ERR(dev->pinctrl);
		dev->pinctrl = NULL;
		if (ret)
			return -EINVAL;
	} else {
		dev->reset_high = pinctrl_lookup_state(dev->pinctrl, "tran_fp_reset_high");
		if (IS_ERR(dev->reset_high))
			goto pin_err;
		dev->reset_low = pinctrl_lookup_state(dev->pinctrl, "tran_fp_reset_low");
		if (IS_ERR(dev->reset_low))
			goto pin_err;
		dev->irq_pin = pinctrl_lookup_state(dev->pinctrl, "tran_fp_pin_irq");
		if (IS_ERR(dev->irq_pin))
			goto pin_err;
		dev->spi_default = pinctrl_lookup_state(dev->pinctrl, "tran_fp_spi_default");
		if (!IS_ERR(dev->spi_default)) {
			ret = pinctrl_select_state(dev->pinctrl, dev->spi_default);
			if (ret) {
				pr_err("%s: select spi default failed %d\n", __func__, ret);
				goto pin_put;
			}
		}
		dev->spi_gpio = pinctrl_lookup_state(dev->pinctrl, "tran_fp_spi_gpio");
		if (IS_ERR(dev->spi_gpio))
			pr_err("%s: spi gpio state missing\n", __func__);
	}

	dev->reset_gpio = of_get_named_gpio(d->of_node, "reset-gpio-std", 0);
	if (dev->reset_gpio < 0) {
		pr_err("%s: no reset-gpio-std (%d)\n", __func__, dev->reset_gpio);
		return -EINVAL;
	}
	dev->irq_gpio = of_get_named_gpio(d->of_node, "irq-gpio-std", 0);
	if (dev->irq_gpio < 0) {
		pr_err("%s: no irq-gpio-std (%d)\n", __func__, dev->irq_gpio);
		return -EINVAL;
	}
	dev->irq = irq_of_parse_and_map(np, 0);
	if (!dev->irq) {
		pr_err("%s: no interrupt\n", __func__);
		return -EINVAL;
	}
	{
		/* <pin microseconds> */
		u32 debounce[2];

		if (!of_property_read_u32_array(np, "debounce", debounce, 2))
			gpiod_set_debounce(gpio_to_desc(dev->irq_gpio),
					   debounce[1]);
	}
	return 0;
pin_err:
	pr_err("%s: pinctrl state lookup failed\n", __func__);
pin_put:
	devm_pinctrl_put(dev->pinctrl);
	dev->pinctrl = NULL;
	return -EINVAL;
}

/* ---------------------------------------------------------------- */
/* input / key navigation                                            */
/* ---------------------------------------------------------------- */

static const u16 tran_fp_keymap[] = {
	[1] = KEY_HOME,  [2] = KEY_POWER, [3] = KEY_MENU,  [4] = KEY_BACK,
	[5] = KEY_CAMERA, [8] = KEY_UP,   [9] = KEY_DOWN,  [10] = KEY_LEFT,
	[11] = KEY_RIGHT, [12] = KEY_VOLUMEDOWN, [13] = 216, [14] = 217,
	[15] = KEY_VOLUMEUP, [16] = 198, [17] = KEY_ENTER, [18] = KEY_WAKEUP,
	[19] = KEY_PAGEUP, [20] = KEY_PAGEDOWN,
};

/* ev[0] = nav code, ev[1] = pressed */
void tran_fp_report_key_nav_event(struct input_dev *input, const u32 *ev)
{
	u16 key = 0xf0;			/* KEY_UNKNOWN for 0, 6, 7, >20 */

	if (ev[0] < ARRAY_SIZE(tran_fp_keymap) && tran_fp_keymap[ev[0]])
		key = tran_fp_keymap[ev[0]];
	pr_info("%s: key %d (nav %u val %u)\n", __func__, key, ev[0], ev[1]);
	/* nav codes 6 and 7 are internal (gesture start/stop): no input event */
	if ((ev[0] & ~1u) != 6) {
		input_event(input, EV_KEY, key, ev[1] != 0);
		input_event(input, EV_SYN, SYN_REPORT, 0);
	}
}
EXPORT_SYMBOL(tran_fp_report_key_nav_event);

int tran_fp_input_init_dev(struct tran_fp_dev *dev);
static int tran_fp_input_init(struct tran_fp_dev *dev)
{
	struct input_dev *in = input_allocate_device();
	int ret;

	if (!in) {
		pr_err("%s: allocate input device failed\n", __func__);
		return -ENOMEM;
	}
	in->name = "tran-keys";
	__set_bit(EV_KEY, in->evbit);
	__set_bit(KEY_HOME, in->keybit);
	__set_bit(KEY_POWER, in->keybit);
	__set_bit(KEY_MENU, in->keybit);
	__set_bit(KEY_BACK, in->keybit);
	__set_bit(KEY_CAMERA, in->keybit);
	__set_bit(KEY_UP, in->keybit);
	__set_bit(KEY_DOWN, in->keybit);
	__set_bit(KEY_LEFT, in->keybit);
	__set_bit(KEY_RIGHT, in->keybit);
	__set_bit(KEY_ENTER, in->keybit);
	__set_bit(KEY_WAKEUP, in->keybit);
	__set_bit(KEY_VOLUMEUP, in->keybit);
	__set_bit(KEY_VOLUMEDOWN, in->keybit);
	__set_bit(KEY_PAGEUP, in->keybit);
	__set_bit(KEY_PAGEDOWN, in->keybit);
	if (dev->vops && dev->vops->customize_input_init)
		dev->vops->customize_input_init(dev);
	ret = input_register_device(in);
	if (ret) {
		pr_err("%s: register input device failed %d\n", __func__, ret);
		input_free_device(in);
		return -ENODEV;
	}
	dev->input = in;
	return 0;
}

int tran_fp_input_init_dev(struct tran_fp_dev *dev)
{
	return tran_fp_input_init(dev);
}
EXPORT_SYMBOL(tran_fp_input_init_dev);

/* ---------------------------------------------------------------- */
/* file operations                                                   */
/* ---------------------------------------------------------------- */

static int tran_fp_open(struct inode *inode, struct file *filp)
{
	struct tran_fp_dev *dev;
	int ret = -ENXIO;

	mutex_lock(&tran_fp_device_list_lock);
	list_for_each_entry(dev, &tran_fp_device_list, device_entry) {
		if (dev->devt == inode->i_rdev) {
			if (!dev->buf) {
				dev->buf = kmalloc(4096, GFP_KERNEL);
				if (!dev->buf) {
					ret = -ENOMEM;
					goto out;
				}
			}
			dev->users++;
			filp->private_data = dev;
			nonseekable_open(inode, filp);
			ret = 0;
			goto out;
		}
	}
	pr_err("%s: nothing for minor %d\n", __func__, iminor(inode));
out:
	mutex_unlock(&tran_fp_device_list_lock);
	return ret;
}

static int tran_fp_release(struct inode *inode, struct file *filp)
{
	struct tran_fp_dev *dev = filp->private_data;

	mutex_lock(&tran_fp_device_list_lock);
	filp->private_data = NULL;
	if (--dev->users == 0) {
		tran_fp_disable_irq(dev);
		kfree(dev->buf);
		dev->buf = NULL;
	}
	mutex_unlock(&tran_fp_device_list_lock);
	return 0;
}

static long tran_fp_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct tran_fp_dev *dev = filp->private_data;
	void __user *uarg = (void __user *)arg;
	u32 val;
	int ret = 0;

	if (!dev)
		return -EINVAL;
	if ((_IOC_DIR(cmd) & _IOC_READ) &&
	    !access_ok(uarg, _IOC_SIZE(cmd)))
		return -EFAULT;
	if ((_IOC_DIR(cmd) & _IOC_WRITE) &&
	    !access_ok(uarg, _IOC_SIZE(cmd)))
		return -EFAULT;

	mutex_lock(&dev->release_lock);
	if (dev->vops && dev->vops->ioctl) {
		long vret = dev->vops->ioctl(dev, cmd, arg);

		if (vret != -ENOIOCTLCMD) {
			mutex_unlock(&dev->release_lock);
			return vret;
		}
	}
	switch (cmd) {
	case TRAN_FP_IOC_DEINIT:
		tran_fp_disable_irq(dev);
		if (dev->irq) {
			free_irq(dev->irq, dev);
			dev->irq = 0;
		}
		if (dev->fb_registered) {
			fb_unregister_client(&dev->fb_nb);
			dev->fb_registered = false;
		}
		break;
	case TRAN_FP_IOC_PWR_ON:
		tran_fp_power_onoff(dev, true);
		break;
	case TRAN_FP_IOC_PWR_OFF:
		tran_fp_power_onoff(dev, false);
		break;
	case TRAN_FP_IOC_PWR_CLK_ON:
		tran_fp_power_onoff(dev, true);
		break;
	case TRAN_FP_IOC_PWR_CLK_OFF:
		tran_fp_power_onoff(dev, false);
		break;
	case TRAN_FP_IOC_DISABLE_IRQ:
		tran_fp_disable_irq(dev);
		break;
	case TRAN_FP_IOC_GET_STATE:
		val = dev->chip_id[0];
		if (copy_to_user(uarg, &val, sizeof(val)))
			ret = -EFAULT;
		break;
	case TRAN_FP_IOC_SET_VALUE:
		dev->user_cmd_state = (u32)arg;
		break;
	case TRAN_FP_IOC_RESET:
		if (arg)
			tran_fp_reset_gpio_high(dev);
		else
			tran_fp_shutdown_sensor(dev);
		break;
	case TRAN_FP_IOC_RESET_HIGH:
		tran_fp_reset_gpio_high(dev);
		break;
	case TRAN_FP_IOC_RESET_LOW:
		tran_fp_shutdown_sensor(dev);
		break;
	case TRAN_FP_IOC_KEY_EVENT: {
		u32 ev[2];

		if (copy_from_user(ev, uarg, sizeof(ev))) {
			ret = -EFAULT;
			break;
		}
		if (dev->input)
			tran_fp_report_key_nav_event(dev->input, ev);
		break;
	}
	case TRAN_FP_IOC_RELEASE:
		if (dev->users) {
			tran_netlink_send(dev, TRAN_FP_NL_REMOVE);
		}
		break;
	default:
		pr_err("%s: unsupported ioctl 0x%x\n", __func__, cmd);
		ret = -EINVAL;
	}
	mutex_unlock(&dev->release_lock);
	return ret;
}


static __poll_t tran_fp_poll(struct file *filp, poll_table *wait)
{
	struct tran_fp_dev *dev = filp->private_data;

	poll_wait(filp, &dev->wq_irq_return, wait);
	return 0;
}

#ifdef CONFIG_COMPAT
static long tran_fp_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	return tran_fp_ioctl(filp, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static const struct file_operations tran_fp_fops = {
	.owner		= THIS_MODULE,
	.open		= tran_fp_open,
	.release	= tran_fp_release,
	.unlocked_ioctl	= tran_fp_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl	= tran_fp_compat_ioctl,
#endif
	.poll		= tran_fp_poll,
	.llseek		= noop_llseek,
};

/* /proc/fp_id */
static int tran_fp_id_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%s\n", tran_fp_dev && tran_fp_dev->vops ? tran_fp_dev->vops->name : "unknown");
	return 0;
}

static int tran_fp_id_open(struct inode *inode, struct file *file)
{
	return single_open(file, tran_fp_id_show, NULL);
}

static const struct proc_ops tran_fp_id_fops = {
	.proc_open	= tran_fp_id_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

/* /sys/kernel/tran_fp/vendor_name: the HAL picks its vendor library by it */
static ssize_t vendor_name_show(struct kobject *kobj,
				struct kobj_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s\n",
			  tran_fp_dev && tran_fp_dev->vops ?
			  tran_fp_dev->vops->name : "unknown");
}
static struct kobj_attribute vendor_name_attr = __ATTR_RO(vendor_name);
static struct kobject *tran_fp_kobj;

static int tran_fp_suspend(struct device *dev)
{
	pr_info("%s\n", __func__);
	return 0;
}

static int tran_fp_resume(struct device *dev)
{
	pr_info("%s\n", __func__);
	return 0;
}

static int tran_fp_probe(struct spi_device *spi)
{
	struct tran_fp_dev *dev;
	int ret;

	pr_info("%s: driver %s\n", __func__, TRAN_FP_DRV_VERSION);
	dev = kzalloc(sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;
	dev->spi = spi;
	tran_fp_dev = dev;
	spi->mode = SPI_MODE_0;
	spi->bits_per_word = 8;
	spi->max_speed_hz = 4000000;
	mutex_init(&dev->buf_lock);
	mutex_init(&dev->release_lock);
	init_waitqueue_head(&dev->wq_irq_return);
	dev->wakelock = wakeup_source_register(NULL, "tran_wakelock");
	dev->wq = alloc_workqueue("tran_fp_wq", WQ_UNBOUND | WQ_HIGHPRI | WQ_FREEZABLE, 1);
	INIT_LIST_HEAD(&dev->device_entry);

	ret = tran_fp_power_init(dev, true);
	if (ret < 0) {
		pr_err("%s: power init failed %d\n", __func__, ret);
		goto err_free;
	}
	ret = tran_fp_power_onoff(dev, true);
	if (ret < 0) {
		pr_err("%s: power on failed %d\n", __func__, ret);
		goto err_free;
	}
	ret = tran_fp_parse_dts_file(dev);
	if (ret < 0) {
		pr_err("%s: parse dts failed\n", __func__);
		goto err_free;
	}
	ret = tran_get_fp_sensor_chip_id(dev);
	if (ret < 0) {
		pr_err("%s: identify sensor failed\n", __func__);
		goto err_free;
	}

	dev->misc.minor = MISC_DYNAMIC_MINOR;
	dev->misc.name = dev->vops->name;
	dev->misc.fops = &tran_fp_fops;
	ret = misc_register(&dev->misc);
	if (ret < 0) {
		pr_err("%s: misc_register failed\n", __func__);
		goto err_free;
	}
	dev->devt = MKDEV(MISC_MAJOR, dev->misc.minor);
	mutex_lock(&tran_fp_device_list_lock);
	list_add(&dev->device_entry, &tran_fp_device_list);
	mutex_unlock(&tran_fp_device_list_lock);

	dev->proc_fp_id = proc_create("fp_id", 0444, NULL, &tran_fp_id_fops);
	tran_fp_kobj = kobject_create_and_add("tran_fp", kernel_kobj);
	if (!tran_fp_kobj ||
	    sysfs_create_file(tran_fp_kobj, &vendor_name_attr.attr))
		pr_err("%s: vendor_name sysfs node failed\n", __func__);
	if (dev->vops->proc_init)
		dev->vops->proc_init(dev);
	ret = tran_fp_input_init(dev);
	if (ret < 0) {
		pr_err("%s: input init failed\n", __func__);
		goto err_misc;
	}
	ret = tran_netlink_init(dev);
	if (ret < 0) {
		pr_err("%s: netlink init failed\n", __func__);
		goto err_input;
	}
	if (dev->vops->irq_init) {
		pinctrl_select_state(dev->pinctrl, dev->irq_pin);
		ret = dev->vops->irq_init(dev);
		if (ret < 0)
			pr_err("%s: irq init failed\n", __func__);
	}
	if (dev->vops->fb_notifier) {
		dev->fb_nb.notifier_call = dev->vops->fb_notifier;
		fb_register_client(&dev->fb_nb);
		dev->fb_registered = true;
	}
	dev->screen_on = true;
	spi_set_drvdata(spi, dev);
	pr_info("%s: done (%s)\n", __func__, dev->vops->name);
	return 0;
err_input:
	input_unregister_device(dev->input);
err_misc:
	kobject_put(tran_fp_kobj);
	misc_deregister(&dev->misc);
err_free:
	tran_fp_dev = NULL;
	kfree(dev);
	return ret;
}

static void tran_fp_remove(struct spi_device *spi)
{
	struct tran_fp_dev *dev = spi_get_drvdata(spi);

	if (dev->fb_registered)
		fb_unregister_client(&dev->fb_nb);
	if (dev->irq)
		free_irq(dev->irq, dev);
	tran_netlink_destroy(dev);
	if (dev->vops && dev->vops->proc_deinit)
		dev->vops->proc_deinit(dev);
	if (dev->proc_fp_id)
		remove_proc_entry("fp_id", NULL);
	kobject_put(tran_fp_kobj);
	input_unregister_device(dev->input);
	mutex_lock(&tran_fp_device_list_lock);
	list_del(&dev->device_entry);
	mutex_unlock(&tran_fp_device_list_lock);
	misc_deregister(&dev->misc);
	destroy_workqueue(dev->wq);
	wakeup_source_unregister(dev->wakelock);
	tran_fp_power_onoff(dev, false);
	tran_fp_power_init(dev, false);
	kfree(dev->buf);
	kfree(dev);
	tran_fp_dev = NULL;
}

static const struct dev_pm_ops tran_fp_pm = {
	SET_SYSTEM_SLEEP_PM_OPS(tran_fp_suspend, tran_fp_resume)
};

static const struct of_device_id tran_fp_of_match[] = {
	{ .compatible = "tran_fp" },
	{ .compatible = "mediatek,tran_fp" },
	{ }
};
MODULE_DEVICE_TABLE(of, tran_fp_of_match);

static struct spi_driver tran_fp_spi_driver = {
	.driver = {
		.name = "tran_fp",
		.pm = &tran_fp_pm,
		.of_match_table = tran_fp_of_match,
	},
	.probe = tran_fp_probe,
	.remove = tran_fp_remove,
};

static int __init tran_fp_init(void)
{
	int ret = tran_fp_vendors_init();

	if (ret)
		return ret;
	return spi_register_driver(&tran_fp_spi_driver);
}

static void __exit tran_fp_exit(void)
{
	spi_unregister_driver(&tran_fp_spi_driver);
	tran_fp_vendors_exit();
}
module_init(tran_fp_init);
module_exit(tran_fp_exit);
MODULE_DESCRIPTION("Transsion common fingerprint framework (tran_fp)");
MODULE_LICENSE("GPL");
