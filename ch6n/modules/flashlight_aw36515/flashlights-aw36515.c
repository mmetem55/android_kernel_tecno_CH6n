// SPDX-License-Identifier: GPL-2.0
/*
 * Awinic AW36515 dual-channel LED flash driver (Tecno CH6n / Camon 18).
 *
 * Reconstructed from the ch6n 4.14.186 vendor kernel Image (Ghidra decompile
 * of aw36515_* at ffffff80087796e4..ffffff800877b080). Register layout is
 * LM3643 compatible; current-to-code formulas and tables are AW36515 specific.
 *
 * Special handling vs. other MTK flashlight drivers:
 *  - registers through pre_flashlight_dev_register() so that several flash ICs
 *    can share the "mediatek,strobe_main" I2C node (see flashlight-core.c)
 *  - ioctl() also handles private commands AW36515_CMD_* issued by that
 *    compat mechanism.
 */

#undef pr_fmt
#define pr_fmt(fmt) KBUILD_MODNAME ": %s: " fmt, __func__

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/types.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/hrtimer.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pinctrl/consumer.h>

#include "flashlight-core.h"
#include "flashlight-dt.h"

#define AW36515_NAME "flashlights-aw36515"
#define AW36515_DTNAME "mediatek,flashlights_aw36515"

/* registers */
#define AW36515_REG_ENABLE      0x01
#define AW36515_REG_FLASH_LED1  0x03
#define AW36515_REG_FLASH_LED2  0x04
#define AW36515_REG_TORCH_LED1  0x05
#define AW36515_REG_TORCH_LED2  0x06
#define AW36515_REG_TORCH_RAMP  0x07
#define AW36515_REG_TIMING      0x08
#define AW36515_REG_FLAG1       0x0a
#define AW36515_REG_FLAG2       0x0b
#define AW36515_REG_DEVICE_ID   0x0c

#define AW36515_MASK_LED1       0x01
#define AW36515_MASK_LED2       0x02
#define AW36515_MODE_TORCH_LED1 0x09
#define AW36515_MODE_TORCH_LED2 0x0a
#define AW36515_MODE_FLASH_LED1 0x0d
#define AW36515_MODE_FLASH_LED2 0x0e
#define AW36515_ID_MASK         0x18

#define AW36515_TORCH_RAMP_VAL  0x09
#define AW36515_TIMING_VAL      0x1f

#define AW36515_CHANNEL_NUM     2
#define AW36515_DUTY_MAX        30
#define AW36515_DEFAULT_TIMEOUT_MS 100

/* hrtimer based HW timeout */
static struct hrtimer aw36515_timer[AW36515_CHANNEL_NUM];

/* private ioctl commands issued by the compat probing code */
enum {
	AW36515_CMD_SET_PART  = 0x14, /* arg: {channel, part} */
	AW36515_CMD_SET_PREON = 0x15, /* arg: {channel, current_mA} */
	AW36515_CMD_COMPAT_INIT = 0x16, /* arg: i2c_client */
	AW36515_CMD_COMPAT_EXIT = 0x17,
	AW36515_CMD_PINCTRL_INIT = 0x18, /* arg: struct pre_flashlight_dev */
};

/* per-part limits (raw values recovered from the firmware, mA) */
struct aw36515_part {
	int max_torch_ma;
	int max_flash_ma;
	int raw[8];        /* semantics unknown, preserved from firmware */
	int duty_num;
	int duty_ma[AW36515_DUTY_MAX];
};

static const struct aw36515_part aw36515_parts[2] = {
	{
		.max_torch_ma = 1000, .max_flash_ma = 2000,
		.raw = { 124, 175, 600, 22, 72, 22, 10, 150 },
		.duty_num = 30,
		.duty_ma = {
			/*
			 * The camera HAL turns the torch on at duty 3.  With the original 68 mA steps that was only 226 mA,
			 * too dim for a torch, so duties 3-7 are packed into the 400-498 mA torch range instead.
			 */
			22, 90, 158, 400, 430, 460, 480, 498, 566, 634,
			702, 770, 838, 906, 974, 1042, 1110, 1178, 1246, 1314,
			1382, 1450, 1518, 1586, 1654, 1722, 1790, 1858, 1926, 1994,
		},
	},
	{
		.max_torch_ma = 500, .max_flash_ma = 1000,
		.raw = { 125, 255, 235, 182, 182, 182, 120, 250 },
		.duty_num = 2,
		.duty_ma = { 255, 650 },
	},
};

/* runtime state of one channel */
struct aw36515_channel {
	int torch_max_duty;   /* levels below this are torch */
	int is_flash;         /* last programmed level uses flash regs */
	int torch_max_ma;
	int flash_max_ma;
	int duty_num;
	int duty_code[AW36515_DUTY_MAX];
};

struct aw36515_chip {
	struct i2c_client *client;
	struct mutex lock;
	bool own_pdata;
};

static struct aw36515_channel aw36515_ch[AW36515_CHANNEL_NUM];
static struct i2c_client *aw36515_i2c_client;
static struct work_struct aw36515_work[AW36515_CHANNEL_NUM];
static int aw36515_timeout_ms[AW36515_CHANNEL_NUM] = {
	AW36515_DEFAULT_TIMEOUT_MS, AW36515_DEFAULT_TIMEOUT_MS };
static int aw36515_state[AW36515_CHANNEL_NUM];
static int aw36515_decouple;
static int aw36515_use_count;
static DEFINE_MUTEX(aw36515_mutex);
static int aw36515_decouple_active;

/* pinctrl */
static struct pinctrl *aw36515_pinctrl;
static struct pinctrl_state *aw36515_hwen_high;
static struct pinctrl_state *aw36515_hwen_low;

static struct flashlight_operations aw36515_ops;

static int aw36515_pinctrl_set(int state)
{
	struct pinctrl_state *s = state ? aw36515_hwen_high : aw36515_hwen_low;

	if (IS_ERR_OR_NULL(aw36515_pinctrl)) {
		pr_err("pinctrl is not available\n");
		return -EINVAL;
	}
	if (IS_ERR_OR_NULL(s) || (state != 0 && state != 1)) {
		pr_err("set err, pin(%d) state(%d)\n", 0, state);
		return -EINVAL;
	}
	return pinctrl_select_state(aw36515_pinctrl, s);
}

/* i2c helpers: take chip lock around smbus access */
static int aw36515_write(u8 reg, u8 val)
{
	struct aw36515_chip *chip = i2c_get_clientdata(aw36515_i2c_client);
	int ret;

	mutex_lock(&chip->lock);
	ret = i2c_smbus_write_byte_data(aw36515_i2c_client, reg, val);
	mutex_unlock(&chip->lock);
	if (ret < 0)
		pr_err("failed writing at 0x%02x\n", reg);
	return ret;
}

static int aw36515_read(u8 reg)
{
	struct aw36515_chip *chip = i2c_get_clientdata(aw36515_i2c_client);
	int ret;

	mutex_lock(&chip->lock);
	ret = i2c_smbus_read_byte_data(aw36515_i2c_client, reg);
	mutex_unlock(&chip->lock);
	if (ret < 0)
		pr_err("failed reading at 0x%02x\n", reg);
	return ret;
}

/* current (mA) -> register code. Torch: ~1.96 mA/step, flash: ~7.83 mA/step */
static int aw36515_ma_to_code(const struct aw36515_channel *c, int ma)
{
	if (ma > c->flash_max_ma)
		return 0xff;
	if (ma == 0)
		return 0;
	if (ma > c->torch_max_ma)
		return (ma * 100 - 391) / 783;
	return (ma * 100 - 98) / 196;
}

static int aw36515_write_duty(int channel, int code, bool flash)
{
	u8 reg;

	if (channel == 0)
		reg = flash ? AW36515_REG_FLASH_LED1 : AW36515_REG_TORCH_LED1;
	else if (channel == 1)
		reg = flash ? AW36515_REG_FLASH_LED2 : AW36515_REG_TORCH_LED2;
	else {
		pr_err("Error channel\n");
		return -EINVAL;
	}
	if (aw36515_write(reg, code) < 0)
		return -EIO;
	udelay(2000);
	return 0;
}

static void aw36515_disable_all(void)
{
	aw36515_write(AW36515_REG_ENABLE, 0);
}

/*
 * Both LEDs share the enable register (bit 0 LED1, bit 1 LED2, bits 3:2 the mode), so the value always covers every
 * LED that is on.  Writing only the LED that just changed would switch the other one off.
 */
static void aw36515_enable(void)
{
	int bits = 0, flash = 0, ch;

	for (ch = 0; ch < AW36515_CHANNEL_NUM; ch++) {
		if (aw36515_state[ch] <= 0)
			continue;
		bits |= ch ? 0x02 : 0x01;
		if (aw36515_state[ch] == 2)
			flash = 1;
	}
	if (!bits)
		aw36515_write(AW36515_REG_ENABLE, 0);
	else
		aw36515_write(AW36515_REG_ENABLE, (flash ? 0x0c : 0x08) | bits);
}

static void aw36515_work_disable(struct work_struct *w)
{
	/* the flash timeout of one LED ran out: the other one keeps its state */
	aw36515_state[w == &aw36515_work[1]] = 0;
	aw36515_enable();
}

static enum hrtimer_restart aw36515_timer_func(struct hrtimer *t)
{
	int ch = (t == &aw36515_timer[1]);

	schedule_work(&aw36515_work[ch]);
	return HRTIMER_NORESTART;
}

static void aw36515_state_reset(void)
{
	aw36515_state[0] = -1;
	aw36515_state[1] = -1;
	aw36515_decouple = 0;
	aw36515_decouple_active = 0;
}

static void aw36515_uninit(void)
{
	aw36515_state_reset();
	aw36515_disable_all();
	aw36515_pinctrl_set(0);
}

/*
 * Torch brightness chosen by the user, in percent of the torch range (0 = the level the camera HAL asks for).
 * Channel 1 is the rear LED and channel 0 the front one, see flashlight-device.c.
 */
static int aw36515_torch_pct[AW36515_CHANNEL_NUM];

#define AW36515_TORCH_MIN_MA 22
#define AW36515_TORCH_MAX_MA 498

static int aw36515_torch_pct_code(int pct)
{
	int ma = AW36515_TORCH_MIN_MA +
		 pct * (AW36515_TORCH_MAX_MA - AW36515_TORCH_MIN_MA) / 100;

	return (ma * 100 - 98) / 196;
}

static int aw36515_set_level(int channel, int level)
{
	struct aw36515_channel *c;
	bool flash;

	if (channel < 0 || channel >= AW36515_CHANNEL_NUM) {
		pr_err("Error channel\n");
		return -EINVAL;
	}
	c = &aw36515_ch[channel];
	if (level < 0)
		level = 0;
	else if (level >= c->duty_num)
		level = c->duty_num - 1;

	flash = level >= c->torch_max_duty;
	c->is_flash = flash;
	if (!flash && aw36515_torch_pct[channel])
		return aw36515_write_duty(channel,
					  aw36515_torch_pct_code(aw36515_torch_pct[channel]), false);
	return aw36515_write_duty(channel, c->duty_code[level], flash);
}

static void aw36515_load_part(int channel, int part)
{
	const struct aw36515_part *p = &aw36515_parts[part & 1];
	struct aw36515_channel *c = &aw36515_ch[channel];
	int i, ma, code;

	c->duty_num = p->duty_num;
	for (i = 0; i < AW36515_DUTY_MAX; i++) {
		if (i < p->duty_num) {
			ma = min(p->duty_ma[i], p->max_torch_ma);
			if (ma > c->torch_max_ma && c->torch_max_duty > i)
				c->torch_max_duty = i;
			code = aw36515_ma_to_code(c, ma);
			if (ma > p->max_torch_ma)
				code = 0xff;
			c->duty_code[i] = code & 0xff;
		} else {
			c->duty_code[i] = c->duty_code[p->duty_num - 1];
		}
	}
}

static int aw36515_ioctl(unsigned int cmd, unsigned long arg)
{
	struct flashlight_dev_arg *fl_arg = (struct flashlight_dev_arg *)arg;
	int channel = fl_arg->channel;
	int val, ret;

	switch (cmd) {
	case AW36515_CMD_SET_PART:
		aw36515_load_part(channel, fl_arg->arg);
		return 0;
	case AW36515_CMD_SET_PREON: {
		struct aw36515_channel *c = &aw36515_ch[channel];
		int ma = min(fl_arg->arg, c->flash_max_ma);
		bool flash = ma > c->torch_max_ma;
		int code = aw36515_ma_to_code(c, ma);

		fl_arg->arg = ma;
		c->is_flash = flash;
		if (channel > 1) {
			pr_err("Error channel\n");
			return 0;
		}
		aw36515_write_duty(channel, code, flash);
		return 0;
	}
	case AW36515_CMD_COMPAT_INIT: {
		struct i2c_client *client = (struct i2c_client *)arg;
		int id;

		aw36515_i2c_client = client;
		hrtimer_setup(&aw36515_timer[0], aw36515_timer_func, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
		hrtimer_setup(&aw36515_timer[1], aw36515_timer_func, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
		aw36515_timeout_ms[0] = aw36515_timeout_ms[1] = AW36515_DEFAULT_TIMEOUT_MS;
		aw36515_pinctrl_set(1);
		udelay(2000);
		id = aw36515_read(AW36515_REG_DEVICE_ID);
		aw36515_pinctrl_set(0);
		if (id >= 0 && !(id & AW36515_ID_MASK))
			flashlight_dev_register(AW36515_NAME, &aw36515_ops);
		aw36515_use_count = 0;
		return 0;
	}
	case AW36515_CMD_COMPAT_EXIT:
		flush_work(&aw36515_work[0]);
		flush_work(&aw36515_work[1]);
		flashlight_dev_unregister(AW36515_NAME);
		return 0;
	case AW36515_CMD_PINCTRL_INIT: {
		struct pre_flashlight_dev *pre = (struct pre_flashlight_dev *)arg;

		aw36515_pinctrl = devm_pinctrl_get(&pre->pdev->dev);
		if (IS_ERR(aw36515_pinctrl))
			pr_err("Failed to get flashlight pinctrl.\n");
		aw36515_hwen_high = pinctrl_lookup_state(aw36515_pinctrl,
							 pre->state_high);
		if (IS_ERR(aw36515_hwen_high))
			pr_err("Failed to init (%s)\n", pre->state_high);
		aw36515_hwen_low = pinctrl_lookup_state(aw36515_pinctrl,
							pre->state_low);
		if (IS_ERR(aw36515_hwen_low))
			pr_err("Failed to init (%s)\n", pre->state_low);
		return 0;
	}

	case FLASH_IOC_SET_TIME_OUT_TIME_MS:
		aw36515_timeout_ms[channel] = fl_arg->arg;
		return 0;

	case FLASH_IOC_SET_DUTY:
		return aw36515_set_level(channel, fl_arg->arg);

	case FLASH_IOC_SET_SCENARIO:
		aw36515_decouple = fl_arg->arg & FLASHLIGHT_SCENARIO_DECOUPLE_MASK;
		aw36515_decouple_active = fl_arg->arg & 3;
		return 0;

	case FLASH_IOC_SET_ONOFF:
		val = fl_arg->arg;
		if (channel < 0 || channel > 1) {
			pr_err("Error channel\n");
			return 0;
		}
		if (val && aw36515_ch[channel].is_flash)
			val = 2;	/* flash pulse */
		aw36515_state[channel] = val;
		if (aw36515_decouple_active) {
			/* the other channel is switched off in couple mode */
			aw36515_state[!channel] = 0;
		}
		if (!val)
			hrtimer_cancel(&aw36515_timer[channel]);
		else if (aw36515_timeout_ms[channel] && aw36515_ch[channel].is_flash)
			hrtimer_start(&aw36515_timer[channel],
				      ms_to_ktime(aw36515_timeout_ms[channel]),
				      HRTIMER_MODE_REL);
		aw36515_enable();
		return 0;

	case FLASH_IOC_IS_CHARGER_READY:
		fl_arg->arg = 1;
		return 0;

	case FLASH_IOC_GET_DUTY_NUMBER:
		fl_arg->arg = aw36515_parts[channel == 0].duty_num;
		return 0;

	case FLASH_IOC_GET_MAX_TORCH_DUTY:
		fl_arg->arg = aw36515_ch[channel].torch_max_duty;
		return 0;

	case FLASH_IOC_GET_DUTY_CURRENT:
		val = fl_arg->arg;
		if (val < 0)
			val = 0;
		else if (val >= aw36515_ch[channel].duty_num)
			val = aw36515_ch[channel].duty_num - 1;
		fl_arg->arg = aw36515_parts[channel == 0].duty_ma[val];
		return 0;

	case FLASH_IOC_GET_HW_FAULT:
		ret = aw36515_read(AW36515_REG_FLAG1);
		if (ret >= 0)
			fl_arg->arg = ret;
		return 0;

	case FLASH_IOC_GET_HW_FAULT2:
		ret = aw36515_read(AW36515_REG_FLAG2);
		if (ret >= 0)
			fl_arg->arg = ret;
		return 0;

	case FLASH_IOC_GET_PRE_ON_TIME_MS:
	case FLASH_IOC_GET_PRE_ON_TIME_MS_DUTY:
		/* no pre-flash timing information: report none */
		fl_arg->arg = 0;
		return 0;

	default:
		pr_info("No such command and arg(%d): (%d, %d)\n",
			channel, _IOC_NR(cmd), fl_arg->arg);
		return -ENOTTY;
	}
}

static int aw36515_open(void)
{
	return 0;
}

static int aw36515_set_driver(int set)
{
	mutex_lock(&aw36515_mutex);
	if (!set) {
		if (--aw36515_use_count == 0)
			aw36515_uninit();
		if (aw36515_use_count < 0)
			aw36515_use_count = 0;
	} else {
		if (aw36515_use_count == 0) {
			aw36515_state_reset();
			aw36515_state[0] = 0;
			aw36515_state[1] = 0;
			aw36515_pinctrl_set(1);
			udelay(2000);
			aw36515_write(AW36515_REG_ENABLE, 0);
			aw36515_write(AW36515_REG_TORCH_RAMP, AW36515_TORCH_RAMP_VAL);
			aw36515_write(AW36515_REG_TIMING, AW36515_TIMING_VAL);
		}
		aw36515_use_count++;
	}
	mutex_unlock(&aw36515_mutex);
	return 0;
}

static int aw36515_release(void)
{
	return aw36515_set_driver(0);
}

static ssize_t aw36515_strobe_store(struct flashlight_arg arg)
{
	aw36515_set_driver(1);
	aw36515_set_level(arg.channel, arg.level);
	aw36515_state[arg.channel] = aw36515_ch[arg.channel].is_flash ? 2 : 1;
	aw36515_enable();
	msleep(arg.dur);
	aw36515_state[arg.channel] = 0;
	aw36515_enable();
	aw36515_set_driver(0);
	return 0;
}

static struct flashlight_operations aw36515_ops = {
	aw36515_open,
	aw36515_release,
	aw36515_ioctl,
	aw36515_strobe_store,
	aw36515_set_driver,
};

static int aw36515_i2c_probe(struct i2c_client *client)
{
	struct aw36515_chip *chip;
	int i, err;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C)) {
		pr_err("Failed to check i2c functionality.\n");
		return -ENODEV;
	}

	chip = kzalloc(sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;
	chip->client = client;
	i2c_set_clientdata(client, chip);
	aw36515_i2c_client = client;
	mutex_init(&chip->lock);

	for (i = 0; i < AW36515_CHANNEL_NUM; i++) {
		INIT_WORK(&aw36515_work[i], aw36515_work_disable);
		hrtimer_setup(&aw36515_timer[i], aw36515_timer_func, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
		aw36515_timeout_ms[i] = AW36515_DEFAULT_TIMEOUT_MS;
	}

	try_to_probe_compatible_driver(AW36515_NAME, client);

	err = flashlight_dev_register(AW36515_NAME, &aw36515_ops);
	if (err) {
		i2c_set_clientdata(client, NULL);
		kfree(chip);
		return -EFAULT;
	}
	aw36515_use_count = 0;
	return 0;
}

static void aw36515_i2c_remove(struct i2c_client *client)
{
	struct aw36515_chip *chip = i2c_get_clientdata(client);

	try_to_remove_compatible_driver(AW36515_NAME, client);
	flush_work(&aw36515_work[0]);
	flush_work(&aw36515_work[1]);
	flashlight_dev_unregister(AW36515_NAME);
	kfree(chip);
}

static const struct i2c_device_id aw36515_i2c_id[] = {
	{ "AW36515", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, aw36515_i2c_id);

static const struct of_device_id aw36515_i2c_of_match[] = {
	{ .compatible = "mediatek,strobe_main" },
	{ }
};
MODULE_DEVICE_TABLE(of, aw36515_i2c_of_match);

static struct i2c_driver aw36515_i2c_driver = {
	.driver = {
		.name = "aw36515",
		.of_match_table = aw36515_i2c_of_match,
	},
	.probe = aw36515_i2c_probe,
	.remove = aw36515_i2c_remove,
	.id_table = aw36515_i2c_id,
};

static ssize_t aw36515_pct_show(int channel, char *buf)
{
	return sysfs_emit(buf, "%d\n", aw36515_torch_pct[channel]);
}

static ssize_t aw36515_pct_store(int channel, const char *buf, size_t count)
{
	int pct, ret;

	ret = kstrtoint(buf, 10, &pct);
	if (ret)
		return ret;
	pct = clamp(pct, 0, 100);
	aw36515_torch_pct[channel] = pct;
	/* a torch that is lit right now follows the slider */
	if (pct && aw36515_state[channel] == 1)
		aw36515_write_duty(channel, aw36515_torch_pct_code(pct), false);
	return count;
}

static ssize_t rear_torch_level_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return aw36515_pct_show(1, buf);
}

static ssize_t rear_torch_level_store(struct device *dev, struct device_attribute *attr,
				      const char *buf, size_t count)
{
	return aw36515_pct_store(1, buf, count);
}

static DEVICE_ATTR_RW(rear_torch_level);

static ssize_t front_torch_level_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return aw36515_pct_show(0, buf);
}

static ssize_t front_torch_level_store(struct device *dev, struct device_attribute *attr,
				       const char *buf, size_t count)
{
	return aw36515_pct_store(0, buf, count);
}
static DEVICE_ATTR_RW(front_torch_level);

static struct attribute *aw36515_attrs[] = {
	&dev_attr_rear_torch_level.attr,
	&dev_attr_front_torch_level.attr,
	NULL,
};
ATTRIBUTE_GROUPS(aw36515);

static int aw36515_probe(struct platform_device *pdev)
{
	int i, ret;

	/*
	 * Register first: the I2C probe runs from i2c_add_driver() and looks this driver up in the pre-registered
	 * list to initialise the HWEN pinctrl.  Registering afterwards left the pinctrl unset.
	 */
	pre_flashlight_dev_register(AW36515_NAME, &aw36515_ops, pdev,
				    "aw36515hwen_high", "aw36515hwen_low");
	ret = i2c_add_driver(&aw36515_i2c_driver);
	if (ret) {
		pre_flashlight_dev_unregister(AW36515_NAME);
		return -EFAULT;
	}

	for (i = 0; i < AW36515_CHANNEL_NUM; i++) {
		struct aw36515_channel *c = &aw36515_ch[i];

		c->torch_max_duty = AW36515_DUTY_MAX;
		c->is_flash = 0;
		c->torch_max_ma = 500;
		c->flash_max_ma = 2000;
		c->duty_num = 0;
		memset(c->duty_code, 0, sizeof(c->duty_code));
	}
	return 0;
}

static void aw36515_remove(struct platform_device *pdev)
{
	i2c_del_driver(&aw36515_i2c_driver);
	pre_flashlight_dev_unregister(AW36515_NAME);
}

static const struct of_device_id aw36515_of_match[] = {
	{ .compatible = AW36515_DTNAME },
	{ }
};
MODULE_DEVICE_TABLE(of, aw36515_of_match);

static struct platform_driver aw36515_platform_driver = {
	.probe = aw36515_probe,
	.remove = aw36515_remove,
	.driver = {
		.name = AW36515_NAME,
		.of_match_table = aw36515_of_match,
		.dev_groups = aw36515_groups,
	},
};

static int __init flashlight_aw36515_init(void)
{
	int ret = platform_driver_register(&aw36515_platform_driver);

	if (ret)
		pr_err("Failed to register platform driver\n");
	return ret;
}

static void __exit flashlight_aw36515_exit(void)
{
	platform_driver_unregister(&aw36515_platform_driver);
}

module_init(flashlight_aw36515_init);
module_exit(flashlight_aw36515_exit);

MODULE_DESCRIPTION("Awinic AW36515 flashlight driver (reconstructed for Tecno CH6n)");
MODULE_LICENSE("GPL v2");
