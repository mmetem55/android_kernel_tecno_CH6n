// SPDX-License-Identifier: GPL-2.0
/*
 * Rumba S4H optical image stabilisation (OIS) controller driver.
 * Transsion (CH6n / Tecno Camon 18) rear camera module.
 *
 * Reconstructed from the stock CH6n 4.14.186 kernel Image.
 *
 *  - I2C slave 0x30 (the original code forces client->addr = 0x30), 16 bit
 *    big-endian register addresses, byte oriented data.
 *  - pinctrl states rumba_vdd_high / rumba_vdd_low drive the LDO enable.
 *  - /dev/rumba_s4h misc device with the ioctls below, sysfs
 *    /sys/class/rumba_s4h/rumba_s4h/rumba_s4h for the factory tools.
 *  - Firmware "IMB-MC8-110420_RUMBA-S4H_rev.25899.bin" (28 KiB, 224 blocks
 *    of 128 bytes) is flashed through register 0x0100.
 */
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/firmware.h>
#include <linux/fs.h>
#include <linux/hrtimer.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/pinctrl/consumer.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define PFX "rumba_s4h::[%s] : "
#define LOG_ERR(fmt, ...) pr_err(PFX fmt, __func__, ##__VA_ARGS__)
#define LOG_INF(fmt, ...) pr_info(PFX fmt, __func__, ##__VA_ARGS__)

#define RUMBA_I2C_ADDR		0x30
#define RUMBA_FW_NAME		"IMB-MC8-110420_RUMBA-S4H_rev.25899.bin"
#define RUMBA_FW_BLOCKS		0xe0
#define RUMBA_FW_BLOCK_SIZE	128
#define RUMBA_FW_BLOCK_DELAY_MS	7

/* ioctl numbers (kernel 'type' 0x70 in the original header) */
#define ANTIPLT_POWERUP		0x7000
#define ANTIPLT_OIS_ON		0x7001
#define ANTIPLT_OIS_OFF		0x7002
#define ANTIPLT_CLOSE		0x7003
#define ANTIPLT_ATA_TEST	0x7009
#define ANTIPLT_GYRO_TEST	0x700a
#define ANTIPLT_GET_POS		0x80107006	/* {u32 size, u64 user ptr}      */
#define ANTIPLT_GET_STATES	0x80047005	/* returns 1 byte                */
#define ANTIPLT_GYRO_CALI	0x80047007	/* returns 1 byte                */
#define ANTIPLT_FW_UPDATE	0x80047008	/* returns 1 byte                */
#define ANTIPLT_SET_NOP		0x40047004

struct rumba_chip {
	struct miscdevice misc;
	struct i2c_client *client;
	struct device *dev;
	struct mutex lock;
	void *plat_data;
	bool plat_data_alloc;
};

static struct i2c_client *g_client;
static struct pinctrl *rumba_pinctrl;
static struct pinctrl_state *rumba_vdd_high, *rumba_vdd_low;
static const struct firmware *rumba_fw;
static struct class *rumba_class;
static struct device *rumba_device;
static unsigned int rumba_s4h_val;
static struct hrtimer rumba_timer;

/* ------------------------------------------------------------------ */
/* low level helpers                                                   */
/* ------------------------------------------------------------------ */

static void iic_send(u16 reg, const u8 *data, u16 len)
{
	u8 buf[0x104] = {};
	int ret;

	if (len > 0x100) {
		LOG_ERR("data length too long!\n");
		return;
	}
	buf[0] = reg >> 8;
	buf[1] = reg & 0xff;
	if (len)
		memcpy(buf + 2, data, len);
	g_client->addr = RUMBA_I2C_ADDR;
	ret = i2c_master_send(g_client, buf, len + 2);
	if (ret < 0)
		pr_err(PFX "I2C Write failed!!!, Addr = 0x%x\n", "IIC_DataSend", reg);
}

static void iic_send8(u16 reg, u8 v)
{
	iic_send(reg, &v, 1);
}

static void iic_send16(u16 reg, u16 v)
{
	u8 d[2] = { v >> 8, v & 0xff };

	iic_send(reg, d, 2);
}

static int iic_read(u16 reg, void *out, int len)
{
	u8 a[2] = { reg >> 8, reg & 0xff };
	int ret;

	g_client->addr = RUMBA_I2C_ADDR;
	ret = i2c_master_send(g_client, a, 2);
	if (ret < 0) {
		pr_err(PFX "I2C Read failed!!!, Addr = 0x%x\n", "IIC_DataRead", reg);
		return ret;
	}
	ret = i2c_master_recv(g_client, out, len);
	if (ret < 0)
		pr_err(PFX "I2C Read failed!!!\n", "IIC_DataRead");
	return ret;
}

static u8 rd8(u16 reg)
{
	u8 v = 0;

	iic_read(reg, &v, 1);
	return v;
}

static u16 rd16(u16 reg)
{
	u8 v[2] = {};

	iic_read(reg, v, 2);
	return v[0] | v[1] << 8;
}

/* wait until register @reg reads @val, @tries * 1 ms */
static int wait_reg(u16 reg, u8 val, short tries)
{
	short i;

	if (rd8(reg) == val)
		return 1;
	for (i = 0; i != tries; i++) {
		msleep_interruptible(1);
		if (rd8(reg) == val)
			return 1;
	}
	LOG_ERR("wait  addr : 0x%x, time out !!!\n", reg);
	return 0;
}

/* ------------------------------------------------------------------ */
/* controller functions                                                */
/* ------------------------------------------------------------------ */

static void rumba_powerup_sequence(void)
{
	pr_info(PFX "E\n", __func__);
	if (pinctrl_select_state(rumba_pinctrl, rumba_vdd_high))
		LOG_ERR("Failed to set rumba_vdd_on\n");
	pr_info(PFX "X\n", __func__);
}

static void rumba_powerdown_sequence(void)
{
	pr_info(PFX "E\n", "rumba_powerdown_sequence");
	if (pinctrl_select_state(rumba_pinctrl, rumba_vdd_low))
		pr_err(PFX "Failed to set rumba_vdd_off\n", "rumba_powerdown_sequence");
	pr_info(PFX "X\n", "rumba_powerdown_sequence");
}

/* OIS enable: write 0x0024 = 1 (servo power), 0x9b2c gate, then 0x9b2a = 1 on / 2 off */
static void setOISEn(bool on)
{
	iic_send16(0x0024, 0x0001);
	iic_send16(0x9b2c, 0x0001);
	LOG_INF("%s\n", on ? "OIS ON" : "OIS OFF");
	iic_send16(0x9b2a, on ? 0x0001 : 0x0002);
}

static u16 getOisError(void)
{
	u16 v = rd16(0x0004);

	LOG_INF("OISERR = 0x%x\n", v);
	return v;
}

static u16 getFwUpError(void)
{
	u16 v = rd16(0x0006);

	LOG_INF("FWUPERR = 0x%x\n", v);
	return v;
}

static u32 getFwUpCheckSum(void)
{
	u32 v = 0;

	iic_read(0x00fc, &v, 4);
	LOG_ERR("CheckSum: 0x%x\n", v);
	return v;
}

static unsigned int getGyro(void)
{
	u16 x = 0, y = 0;

	iic_read(0x0082, &x, 2);
	LOG_INF("gyro x = 0x%x\n", x);
	iic_read(0x0084, &y, 2);
	LOG_INF("gyro y = 0x%x\n", y);
	rumba_s4h_val = y;
	return rumba_s4h_val;
}

static void __maybe_unused setGLimit(void)
{
	iic_send16(0x5202, 3000);
	iic_send16(0x5c02, 3000);
	iic_send16(0x5e02, 3000);
}

static void OISReset(void)
{
	iic_send16(0x0018, 0x0001);
	mdelay(100);
	iic_send16(0x0320, 0x3f20);
	mdelay(50);
	iic_send16(0x0024, 0x0001);
	msleep(99);
	LOG_INF("OIS reset done\n");
	LOG_INF("OIS state = 0x%x\n", rd16(0x9b00));
}

static u8 getState(void)
{
	u16 v = 0;

	iic_read(0x9b28, &v, 2);
	LOG_INF("state = 0x%x\n", v >> 8);
	return v >> 8;
}

static void gyro_test(void)
{
	u8 d[4];
	u16 xo, yo, g;

	setOISEn(false);
	xo = rd16(0x1a02);
	yo = rd16(0x1c02);
	g = rd16(0x1c02);
	d[0] = xo & 0xff; d[1] = xo >> 8; d[2] = g & 0xff; d[3] = g >> 8;
	(void)yo;
	iic_send(0x0022, d, 4);
	{
		u8 s[3] = { 0x01, 0x03, 0x50 };

		iic_send(0x0018, s, 3);
	}
	setOISEn(true);
}

static void __maybe_unused getRegisterData(void)
{
	LOG_INF("0x9b2a = 0x%x\n", rd8(0x9b2a));
	LOG_INF("0x9b28 = 0x%x\n", rd16(0x9b28));
	LOG_INF("0x0002 = 0x%x\n", rd8(0x0002));
	LOG_INF("0x02fd = 0x%x\n", rd8(0x02fd));
}

static void __maybe_unused getRegistergyroData(void)
{
	LOG_INF("0x0240 = 0x%x\n", rd8(0x0240));
	LOG_INF("0x0241 = 0x%x\n", rd8(0x0241));
	LOG_INF("0x0242 = 0x%x\n", rd8(0x0242));
}

static void __maybe_unused getRegistergyrogain(void)
{
	u32 v = 0;

	iic_read(0x0254, &v, 4); LOG_INF("gain 0x0254 = 0x%x\n", v);
	iic_read(0x0258, &v, 4); LOG_INF("gain 0x0258 = 0x%x\n", v);
	iic_read(0x027c, &v, 4); LOG_INF("gain 0x027c = 0x%x\n", v);
	iic_read(0x0294, &v, 4); LOG_INF("gain 0x0294 = 0x%x\n", v);
}

static void forATATest(void)
{
	int i;

	rumba_powerup_sequence();
	iic_send8(0x0080, 1);
	setOISEn(true);
	for (i = 0; i < 31; i++) {
		getGyro();
		mdelay(20);
	}
}

/* flash result check: returns via log only, like the original */
static void __maybe_unused FlashWriteResultCheck(void)
{
	u8 v;

	LOG_INF("E\n");
	iic_send8(0x0027, 0xaa);
	iic_send8(0x0003, 0x01);
	msleep(190);
	iic_send8(0x0036, 0x01);
	msleep(190);
	wait_reg(0x0036, 0, 5000);
	iic_send8(0x000e, 0x07);
	msleep(290);
	v = rd8(0x000e);
	LOG_INF("flash status 0x0e = 0x%x\n", v);
	v = rd8(0x0027);
	if (v == 0xaa)
		LOG_INF("flash write OK\n");
	else
		LOG_INF("flash write NG\n");
	LOG_INF("X\n");
}

/* returns 1 on success */
static int GyrosensorCalibration(void)
{
	u16 xo, yo, xn, yn;

	LOG_INF("E\n");
	setOISEn(false);
	xo = rd16(0x0248);
	LOG_INF("gyro offset x = 0x%x\n", xo);
	yo = rd16(0x024a);
	LOG_INF("gyro offset y = 0x%x\n", yo);

	iic_send8(0x0014, 1);
	LOG_INF("cali start 0x14 = 0x%x\n", rd8(0x0014));
	wait_reg(0x0014, 0, 5000);

	if (getOisError() & 0x23) {
		LOG_ERR("OISERR register err : 0x%x\n", getOisError());
		return 0;
	}
	xn = rd16(0x0248);
	LOG_INF("new gyro offset x = 0x%x\n", xn);
	yn = rd16(0x024a);
	LOG_INF("new gyro offset y = 0x%x\n", yn);

	if (xn != xo || yn != yo) {
		iic_send8(0x0003, 1);		/* store offsets to flash */
		msleep(190);
		iic_send16(0x0248, 0);
		iic_send16(0x024a, 0);
		LOG_INF("clear gyro offset x = 0x%x\n", rd16(0x0248));
		LOG_INF("clear gyro offset y = 0x%x\n", rd16(0x024a));
		iic_send8(0x000d, 1);
		iic_send8(0x000e, 6);
		mdelay(20);
		setOISEn(true);
		xo = rd16(0x0248);
		yo = rd16(0x024a);
		if (xn == xo && yn == yo)
			return 1;
	}
	return 0;
}

static int fwUpdate(void)
{
	const u8 *fw;
	u32 sum = 0, offs;
	u32 fw_sum_a = 0, fw_sum_b = 0;
	int i;

	LOG_INF("E\n");
	if (!rumba_fw) {
		LOG_ERR("firmware is NULL\n\n");
		return 0;
	}
	fw = rumba_fw->data;
	setOISEn(false);
	msleep(80);
	iic_send8(0x000c, 0x00);		/* enter flash mode */
	msleep(65);
	iic_read(0x027c, &fw_sum_a, 4);		/* keep calibration words across update */
	iic_read(0x0294, &fw_sum_b, 4);

	for (i = 0; i < RUMBA_FW_BLOCKS; i++) {
		iic_send(0x0100, fw + i * RUMBA_FW_BLOCK_SIZE, RUMBA_FW_BLOCK_SIZE);
		mdelay(RUMBA_FW_BLOCK_DELAY_MS);
	}
	if (getFwUpError())
		return 0;

	for (offs = 0; offs < 0x7000; offs += 2)
		sum += fw[offs] | fw[offs + 1] << 8;
	LOG_ERR("CheckSum: 0x%x\n", sum & 0xffff);
	{
		u8 d[4] = { sum & 0xff, (sum >> 8) & 0xff, 0x00, 0x80 };

		iic_send(0x0008, d, 4);
	}
	msleep(300);
	if (getFwUpError())
		return 0;

	getFwUpCheckSum();
	msleep(80);
	LOG_INF("flash verify\n");
	iic_send8(0x0036, 0x21);
	msleep(200);
	iic_send(0x027c, (u8 *)&fw_sum_a, 4);
	iic_send(0x0294, (u8 *)&fw_sum_b, 4);
	iic_send8(0x0003, 1);
	msleep(200);
	LOG_INF("update done\n");
	setOISEn(true);
	LOG_INF("X\n");
	return 1;
}

static void rumba_close(void)
{
	LOG_INF("E\n");
	setOISEn(false);
	rumba_powerdown_sequence();
	LOG_INF("X\n");
}

/* ------------------------------------------------------------------ */
/* ioctl / sysfs                                                       */
/* ------------------------------------------------------------------ */

static long rumba_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	u8 r;

	switch (cmd) {
	case ANTIPLT_GET_STATES:
		LOG_ERR("ANTIPLT_GET_STATES\n");
		r = getState();
		return copy_to_user((void __user *)arg, &r, 1) ? -EFAULT : 0;
	case ANTIPLT_GYRO_CALI:
		LOG_ERR("ANTIPLT_GYRO_CALI\n");
		setOISEn(false);
		r = GyrosensorCalibration();
		return copy_to_user((void __user *)arg, &r, 1) ? -EFAULT : 0;
	case ANTIPLT_FW_UPDATE:
		LOG_ERR("ANTIPLT_FW_UPDATE\n");
		setOISEn(false);
		r = fwUpdate();
		return copy_to_user((void __user *)arg, &r, 1) ? -EFAULT : 0;
	case ANTIPLT_POWERUP:
		rumba_powerup_sequence();
		OISReset();
		setOISEn(false);
		getState();
		return 0;
	case ANTIPLT_OIS_ON:
		setOISEn(true);
		getState();
		return 0;
	case ANTIPLT_OIS_OFF:
		setOISEn(false);
		return 0;
	case ANTIPLT_CLOSE:
		rumba_close();
		return 0;
	case ANTIPLT_ATA_TEST:
		forATATest();
		return 0;
	case ANTIPLT_GYRO_TEST:
		gyro_test();
		return 0;
	case ANTIPLT_GET_POS: {
		/* user passes {u32 size; u32 pad; u64 buf}; we return 0x28 bytes of position data */
		struct { u32 size; u32 pad; u64 buf; } in;
		u16 raw[0x18] = {};
		u64 *out;
		u8 rb[0x30] = {};

		if (copy_from_user(&in, (void __user *)arg, sizeof(in)))
			return -EFAULT;
		out = kzalloc(in.size ? in.size : 0x28, GFP_KERNEL);
		if (!out)
			return -ENOMEM;
		iic_send16(0x1001, 0);	/* select the position block (original sends 0x1001 LE) */
		iic_read(0x0110, rb, 0x30);
		memcpy(raw, rb + 2, sizeof(raw));
		memcpy((u8 *)out + 8, raw, 0x20);
		out[0] = (u64)((rb[0] | rb[1] << 8) * 0x7d >> 1);
		if (copy_to_user((void __user *)(unsigned long)in.buf, out, 0x28)) {
			kfree(out);
			return -EFAULT;
		}
		kfree(out);
		return 0;
	}
	case ANTIPLT_SET_NOP:
		return 0;
	default:
		pr_err(PFX "unsupported ioctl: type %#x nr %#lx\n", "rumba_ioctl", cmd & 0xff, arg);
		return -EINVAL;
	}
}

static int rumba_release(struct inode *inode, struct file *file)
{
	rumba_powerdown_sequence();
	return 0;
}

static const struct file_operations rumba_fops = {
	.owner		= THIS_MODULE,
	.unlocked_ioctl	= rumba_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl	= rumba_ioctl,
#endif
	.release	= rumba_release,
};

static ssize_t rumba_s4h_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	pr_info(PFX "%u\n", "rumba_s4h_show", rumba_s4h_val);
	return sprintf(buf, "%u\n", rumba_s4h_val);
}

static ssize_t rumba_s4h_store(struct device *dev, struct device_attribute *attr,
			       const char *buf, size_t count)
{
	unsigned int v = 0;
	char name[0x40];

	sscanf(buf, "%d", &v);
	pr_info(PFX "echo %d\n", "rumba_s4h_store", v);
	rumba_s4h_val = v;
	switch (v) {
	case 0:
		rumba_powerup_sequence();
		OISReset();
		setOISEn(false);
		getState();
		break;
	case 1:
		setOISEn(true);
		getState();
		break;
	case 2:
		setOISEn(false);
		break;
	case 3:
		rumba_close();
		break;
	case 4:
		GyrosensorCalibration();
		break;
	case 5:
		rumba_powerup_sequence();
		memset(name, 0, sizeof(name));
		strscpy(name, RUMBA_FW_NAME, sizeof(name));
		g_client->addr = RUMBA_I2C_ADDR;
		if (request_firmware(&rumba_fw, name, &g_client->dev))
			pr_err(PFX "update_firmware_request failed\n", "update_firmware_request");
		fwUpdate();
		if (rumba_fw)
			release_firmware(rumba_fw);
		rumba_fw = NULL;
		break;
	case 6:
		getGyro();
		break;
	case 7:
		forATATest();
		break;
	case 8:
		gyro_test();
		break;
	}
	return count;
}
static DEVICE_ATTR(rumba_s4h, 0664, rumba_s4h_show, rumba_s4h_store);

/* ------------------------------------------------------------------ */
/* drivers                                                             */
/* ------------------------------------------------------------------ */

static enum hrtimer_restart rumba_timer_func(struct hrtimer *t)
{
	return HRTIMER_NORESTART;
}

static int rumba_i2c_probe(struct i2c_client *client)
{
	struct rumba_chip *chip;
	int ret;

	pr_info(PFX "E\n", __func__);
	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C)) {
		LOG_ERR("Failed to check i2c functionality.\n");
		return -ENOTSUPP;
	}
	chip = kzalloc(sizeof(*chip), GFP_KERNEL);
	if (!chip)
		return -ENOMEM;
	chip->client = client;
	chip->plat_data = dev_get_platdata(&client->dev);
	if (!chip->plat_data) {
		LOG_ERR("Platform data does not exist\n");
		chip->plat_data = kzalloc(5, GFP_KERNEL);
		if (!chip->plat_data) {
			LOG_ERR("Failed to allocate memory.\n");
			kfree(chip);
			return -ENOMEM;
		}
		chip->plat_data_alloc = true;
	}
	i2c_set_clientdata(client, chip);
	g_client = client;
	chip->misc.minor = MISC_DYNAMIC_MINOR;
	chip->misc.name = "rumba_s4h";
	chip->misc.fops = &rumba_fops;
	ret = misc_register(&chip->misc);
	if (ret < 0)
		LOG_ERR("Error: misc_register returned %d\n", ret);
	mutex_init(&chip->lock);
	hrtimer_setup(&rumba_timer, rumba_timer_func, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	pinctrl_select_state(rumba_pinctrl, rumba_vdd_low);
	pr_info(PFX "X\n", __func__);
	return 0;
}

static void rumba_i2c_remove(struct i2c_client *client)
{
	struct rumba_chip *chip = i2c_get_clientdata(client);

	misc_deregister(&chip->misc);
	if (chip->plat_data_alloc)
		kfree(chip->plat_data);
	kfree(chip);
}

static const struct of_device_id rumba_of_match[] = {
	{ .compatible = "mediatek,rumba_s4h" },
	{ }
};
static const struct i2c_device_id rumba_i2c_id[] = {
	{ "rumba_s4h", 0 },
	{ }
};

static struct i2c_driver rumba_i2c_driver = {
	.probe		= rumba_i2c_probe,
	.remove		= rumba_i2c_remove,
	.id_table	= rumba_i2c_id,
	.driver		= {
		.name		= "rumba_s4h",
		.of_match_table	= rumba_of_match,
	},
};

static int rumba_probe(struct platform_device *pdev)
{
	int ret = 0;

	pr_info(PFX "E\n", __func__);
	rumba_pinctrl = devm_pinctrl_get(&pdev->dev);
	if (IS_ERR(rumba_pinctrl)) {
		LOG_ERR("Failed to get rumba pinctrl.\n");
		ret = PTR_ERR(rumba_pinctrl);
	}
	rumba_vdd_high = pinctrl_lookup_state(rumba_pinctrl, "rumba_vdd_high");
	if (IS_ERR(rumba_vdd_high)) {
		LOG_ERR("Failed to init rumba_vdd_on\n");
		ret = PTR_ERR(rumba_vdd_high);
	}
	rumba_vdd_low = pinctrl_lookup_state(rumba_pinctrl, "rumba_vdd_low");
	if (IS_ERR(rumba_vdd_low)) {
		LOG_ERR("Failed to init rumba_vdd_off\n");
		ret = PTR_ERR(rumba_vdd_low);
	}
	if (ret) {
		LOG_ERR("Failed to init pinctrl.\n");
		return -1;
	}
	if (i2c_add_driver(&rumba_i2c_driver)) {
		LOG_ERR("Failed to add i2c driver.\n");
		return -1;
	}
	pr_info(PFX "X\n", __func__);
	return 0;
}

static void rumba_remove(struct platform_device *pdev)
{
	i2c_del_driver(&rumba_i2c_driver);
}

static const struct of_device_id rumba_platform_of_match[] = {
	{ .compatible = "mediatek,rumba_s4h_pdev" },
	{ }
};

static struct platform_driver rumba_platform_driver = {
	.probe	= rumba_probe,
	.remove	= rumba_remove,
	.driver	= {
		.name		= "rumba_s4h_pdev",
		.of_match_table	= rumba_platform_of_match,
	},
};

static int __init rumba_init(void)
{
	int ret;

	pr_info(PFX "E\n", __func__);
	ret = platform_driver_register(&rumba_platform_driver);
	if (ret) {
		LOG_ERR("Failed to register platform driver\n");
		return ret;
	}
	rumba_class = class_create("rumba_s4h");
	if (IS_ERR(rumba_class)) {
		pr_info(PFX "Unable to create class, err = %d\n", __func__, (int)PTR_ERR(rumba_class));
		return 0;
	}
	rumba_device = device_create(rumba_class, NULL, 0, NULL, "rumba_s4h");
	if (!rumba_device) {
		pr_info(PFX "Unable to create device\n", __func__);
	} else {
		device_create_file(rumba_device, &dev_attr_rumba_s4h);
		pr_info(PFX "Done\n", __func__);
	}
	return 0;
}

static void __exit rumba_exit(void)
{
	platform_driver_unregister(&rumba_platform_driver);
}

module_init(rumba_init);
module_exit(rumba_exit);
MODULE_DESCRIPTION("Rumba S4H OIS controller driver (Transsion)");
MODULE_LICENSE("GPL");
