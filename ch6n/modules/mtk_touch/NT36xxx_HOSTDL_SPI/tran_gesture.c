// SPDX-License-Identifier: GPL-2.0
/*
 * Transsion wakeup-gesture bookkeeping + tpd sysfs attributes of the CH6n NVT touch driver.
 * Reconstructed from the stock image (gesture_init_node/setgesturestatus/GestureHandle/
 * gesture_data_{read,write}/gesture_status_read/SetDozeStatus/tp_vendor_show/tp_firmware_version_show).
 *
 * State (stock names unknown, layout from the image):
 *   gst_a  group "letters" (w o m e c z s v ^ >)       gst_b  ids 0xaa 0xab 0xba 0xbb
 *   gst_c  id 0xcc                                      gst_state  cached ((a|b)&1)|c
 *   gst_map[32] one bit per gesture code (code>>3, code&7)
 *   gbuf   last reported gesture: [0]=code [1]=n1 (<=64) [3]=n3 (<=80), size = 4 + 4*n1 + n3
 * procfs: /proc/gesture_function (r/w, 0666) and /proc/gesture_state (r, 0666).
 */
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/input.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include "nt36xxx.h"
#include "../tpd.h"

#define GBUF_SIZE 349

/*
 * false (stock ROM): every gesture is KEY_F13, userspace reads which one from /proc/gesture_function.
 * true (AOSP/LineageOS): double tap is KEY_WAKEUP and every other gesture has a key of its own.
 */
static bool aosp_keys;
module_param(aosp_keys, bool, 0644);

static const struct {
	u8 code;
	u16 key;
} gesture_keys[] = {
	{ 204, KEY_WAKEUP },		/* double tap */
	{ 'c', KEY_MACRO1 },
	{ 'e', KEY_MACRO2 },
	{ 'm', KEY_MACRO3 },
	{ 'o', KEY_MACRO4 },
	{ 's', KEY_MACRO5 },
	{ 'v', KEY_MACRO6 },
	{ 'w', KEY_MACRO7 },
	{ 'z', KEY_MACRO8 },
	{ 186, KEY_MACRO9 },		/* swipe up */
	{ 171, KEY_MACRO10 },		/* swipe down */
	{ 187, KEY_MACRO11 },		/* swipe left */
	{ 170, KEY_MACRO12 },		/* swipe right */
};

void gesture_set_capabilities(struct input_dev *in)
{
	int i;

	/* stock registers F13 and F14 */
	input_set_capability(in, EV_KEY, KEY_F13);
	input_set_capability(in, EV_KEY, KEY_F14);
	for (i = 0; i < ARRAY_SIZE(gesture_keys); i++)
		input_set_capability(in, EV_KEY, gesture_keys[i].key);
}

static u16 gesture_key(u8 code)
{
	int i;

	if (aosp_keys)
		for (i = 0; i < ARRAY_SIZE(gesture_keys); i++)
			if (gesture_keys[i].code == code)
				return gesture_keys[i].key;
	return KEY_F13;
}

static DEFINE_MUTEX(gesture_data_mutex);
static u8 gbuf[GBUF_SIZE];		/* [10..] = {code, n1, ?, n3, data...} in the stock layout */
#define G_CODE	gbuf[0]
#define G_N1	gbuf[1]
#define G_N3	gbuf[3]
static u8 gst_a, gst_b, gst_c;
static u32 gst_state;
static u8 gst_map[32];
static u8 gst_cur_code;

#define SGS_ENABLE	0x4701
#define SGS_DISABLE	0x4702
#define SGS_SETBIT	0x4703
#define SGS_CLRBIT	0x4704
#define SGS_CLEAR	0x4707
#define SGS_GETDATA	0x80004706

bool SetDozeStatus(void)
{
	return ((gst_a | gst_b) & 1) | gst_c;
}
EXPORT_SYMBOL(SetDozeStatus);

static inline u32 gst_recalc(void)
{
	return ((gst_a | gst_b) & 1) | gst_c;
}

void gesture_clear_data(void)
{
	mutex_lock(&gesture_data_mutex);
	memset(gbuf, 0, 4);
	mutex_unlock(&gesture_data_mutex);
}
EXPORT_SYMBOL(gesture_clear_data);

/* stock setgesturestatus(cmd, arg): cmd & 0xC000FFFF selects the operation */
int setgesturestatus(u32 cmd, unsigned long arg)
{
	u32 c = cmd & 0xC000FFFF;
	size_t sz;

	switch (c - SGS_ENABLE) {
	case 0:
		pr_info("NVT-ts: setgesturestatus: enable\n");
		gst_a = 1;
		gst_state = 1;
		return 0;
	case 1:
		pr_info("NVT-ts: setgesturestatus: disable\n");
		gst_a = 0;
		gst_state = gst_recalc();
		return 0;
	case 2:
		gst_map[(arg >> 3) & 0x1f] |= 1 << (arg & 7);
		gst_state = gst_recalc();
		pr_info("NVT-ts: setgesturestatus: set id %lu state %u\n", arg, gst_state);
		return 0;
	case 3:
		if (gst_map[(arg >> 3) & 0x1f] & (1 << (arg & 7))) {
			gst_map[(arg >> 3) & 0x1f] &= ~(1 << (arg & 7));
			pr_info("NVT-ts: setgesturestatus: clear id %lu state %u\n", arg, gst_state);
		}
		return 0;
	case 6:
		pr_info("NVT-ts: setgesturestatus: clear data\n");
		gesture_clear_data();
		return 0;
	case 4:
	case 5:
		return 0;
	}
	if (c != SGS_GETDATA)
		return 0;

	pr_info("NVT-ts: setgesturestatus: get data\n");
	mutex_lock(&gesture_data_mutex);
	if (G_N1 > 64)
		G_N1 = 64;
	if (G_N3 > 80)
		G_N3 = 80;
	sz = G_N3 + G_N1 * 4 + 4;
	if (sz >= 340) {
		WARN(1, "Buffer overflow detected (%d < %zu)!\n", 340, sz);
		mutex_unlock(&gesture_data_mutex);
		return 0;
	}
	if (copy_to_user((void __user *)arg, gbuf, sz))
		pr_err("NVT-ts: setgesturestatus: copy_to_user failed\n");
	mutex_unlock(&gesture_data_mutex);
	return 0;
}
EXPORT_SYMBOL(setgesturestatus);

int GestureHandle(void)
{
	struct input_dev *in = ts->input_dev;
	u8 code = gst_cur_code;
	u16 key = gesture_key(code);

	if (!gst_a && !gst_b && !gst_c)
		return -1;
	if (!(gst_map[code >> 3] & (1 << (code & 7))))
		return -1;
	if (code >= 'a' && code <= 'z' && !gst_a) {
		pr_info("NVT-ts: GestureHandle: letter gestures disabled\n");
		return -1;
	}
	G_CODE = code;
	G_N1 = 0;
	gbuf[2] = 0;
	G_N3 = 0;
	pr_info("NVT-ts: GestureHandle: code 0x%02x\n", code);
	input_event(in, EV_KEY, key, 1);
	input_event(in, EV_SYN, SYN_REPORT, 0);
	input_event(in, EV_KEY, key, 0);
	input_event(in, EV_SYN, SYN_REPORT, 0);
	return 0;
}
EXPORT_SYMBOL(GestureHandle);

/* IC gesture id -> reported code */
void GestureIdTranslate(int id)
{
	u8 c = 204;

	pr_info("NVT-ts: GestureIdTranslate: id %d\n", id);
	switch (id) {
	case 12: c = 'c'; break;
	case 13: c = 'w'; break;
	case 14: c = 'v'; break;
	case 16: c = 'z'; break;
	case 17: c = 'm'; break;
	case 18: c = 'o'; break;
	case 19: c = 'e'; break;
	case 20: c = 's'; break;
	case 21: c = 186; break;
	case 22: c = 171; break;
	case 23: c = 187; break;
	case 24: c = 170; break;
	default: break;			/* 15 and everything else: 0xcc */
	}
	gst_cur_code = c;
	GestureHandle();
}
EXPORT_SYMBOL(GestureIdTranslate);

static ssize_t gesture_data_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
	char *k = kmalloc(4096, GFP_KERNEL);
	size_t len, ret;

	if (!k)
		return -ENOMEM;
	len = sprintf(k, "%c\n", G_CODE == 204 ? 'f' : G_CODE);
	if (*ppos >= len) {
		kfree(k);
		return 0;
	}
	ret = copy_to_user(buf, k, len);
	*ppos += len;
	kfree(k);
	/* stock returns the number of bytes NOT copied on failure, len otherwise */
	return ret ? (ssize_t)ret : (ssize_t)len;
}

/* "<id><grp><op>": op 1 enable / 2 disable; grp 'a'..'c' ids 0xaa.. via strtoul, '0' plain letter, 'l' = all */
static ssize_t gesture_data_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
	char s[4] = "000";
	unsigned long id;

	if (count < 3 || copy_from_user(s, buf, 3))
		return count;
	if (s[1] == 'l') {
		if (s[2] == '1')
			setgesturestatus(SGS_ENABLE, 0);
		else if (s[2] == '2')
			setgesturestatus(SGS_DISABLE, 0);
		else
			pr_err("NVT-ts: gesture_data_write: bad op %c\n", s[2]);
		return count;
	}
	if (s[2] != '1' && s[2] != '2') {
		pr_err("NVT-ts: gesture_data_write: bad op %c\n", s[2]);
		return count;
	}
	if (s[1] == '0') {		/* plain letter gesture */
		if ((unsigned char)s[0] < 'A' || (unsigned char)s[0] > 'z')
			return count;
		setgesturestatus(s[2] == '1' ? SGS_SETBIT : SGS_CLRBIT, (unsigned char)s[0]);
		return count;
	}
	if (s[1] >= 'a' && s[1] <= 'c') {	/* two hex digits: gesture id (0xaa 0xab 0xba 0xbb 0xcc) */
		char t[3] = { s[0], s[1], 0 };

		id = simple_strtoul(t, NULL, 16);
		if (id - 170 <= 34 && ((1ULL << (id - 170)) & 0x30003)) {
			if (s[2] == '1')
				gst_b = 1;
			else
				gst_b = 0;
		} else if (id == 204) {
			gst_c = (s[2] == '1');
		} else {
			pr_err("NVT-ts: gesture_data_write: bad id 0x%lx\n", id);
			return count;
		}
		setgesturestatus(s[2] == '1' ? SGS_SETBIT : SGS_CLRBIT, id);
		return count;
	}
	pr_err("NVT-ts: gesture_data_write: bad group %c\n", s[1]);
	return count;
}

#define GBIT(c)	((gst_map[(c) >> 3] >> ((c) & 7)) & 1)
static ssize_t gesture_status_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
	char *k = kmalloc(4096, GFP_KERNEL);
	ssize_t len, ret;

	if (!k)
		return -ENOMEM;
	len = sprintf(k, "%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%c:%d;\n%s:%d;\n%s:%d;\n",
		      'w', GBIT('w'), 'o', GBIT('o'), 'm', GBIT('m'), 'e', GBIT('e'), 'c', GBIT('c'),
		      'z', GBIT('z'), 's', GBIT('s'), 'v', GBIT('v'), '^', GBIT('^'), '>', GBIT('>'),
		      "cc", GBIT(204), "all", gst_a);
	if (*ppos >= len) {
		kfree(k);
		return 0;
	}
	ret = copy_to_user(buf, k, len);
	*ppos += len;
	kfree(k);
	return ret ? ret : len;
}

static ssize_t gesture_status_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
	return 0;
}

static const struct proc_ops gesture_function_ops = {
	.proc_read = gesture_data_read,
	.proc_write = gesture_data_write,
};
static const struct proc_ops gesture_state_ops = {
	.proc_read = gesture_status_read,
	.proc_write = gesture_status_write,
};

int gesture_init_node(void)
{
	mutex_init(&gesture_data_mutex);
	memset(gbuf, 0, sizeof(gbuf));
	if (!proc_create("gesture_function", 0666, NULL, &gesture_function_ops)) {
		pr_err("NVT-ts: gesture_init_node: create gesture_function failed\n");
		return -1;
	}
	if (!proc_create("gesture_state", 0666, NULL, &gesture_state_ops)) {
		pr_err("NVT-ts: gesture_init_node: create gesture_state failed\n");
		return -1;
	}
	return 0;
}

void gesture_deinit_node(void)
{
	remove_proc_entry("gesture_function", NULL);
}

/* tpd sysfs attributes (stock tp_firmware_version / tp_vendor, mode 0644) */
u8 nvt_bin_fw_ver;	/* FW_VER byte of the last parsed firmware image */

static ssize_t tp_firmware_version_show(struct device *dev, struct device_attribute *a, char *buf)
{
	nvt_get_fw_info();
	return snprintf(buf, 32, "0x%02x,bv:0x%02x\n", ts->fw_ver, nvt_bin_fw_ver);
}

static ssize_t tp_firmware_version_store(struct device *dev, struct device_attribute *a, const char *buf, size_t count)
{
	return count;
}

static const struct { const char *lcm, *vendor; } tp_vendor_tbl[] = {
	{ "nt36526_hdp_dsi_vdo_tm_tm_x690", "TM_NT36526_00" },
	{ "nt36525c_hdp_dsi_vdo_tm_tm_kf8", "TM_NT36525c_00" },
	{ "nt36672c_fhdp_dsi_vdo_boe_txd_x693", "TXD_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_cphy_vdo_txd_boe_x695", "TXD_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_tm_tm_cg7", "TM_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_cphy_vdo_tm_tm_cg8", "TM_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_boe_txd_le7", "TXD_NT36672C_00" },
	{ "nt36525c_hdp_dsi_vdo_tm_tm_cg6", "TM_NT36525c_00" },
	{ "nt36525b_hdp_dsi_vdo_txd_boe_x683c", "TXD_NT36525b_00" },
	{ "nt36672c_fhdp_dsi_cphy_vdo_tm_tm_x6810", "TM_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_dsc_hx_sharp_x6812", "HX_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_hx_sharp_x6812c", "HX_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_hx_sharp_kg8", "HX_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_dsc_hx_sharp_ch6n", "HX_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_dsc_tm_tm_x6812", "TM_NT36672C_01" },
	{ "nt36672c_fhdp_dsi_vdo_tm_tm_x6812c", "TM_NT36672C_01" },
	{ "nt36672c_fhdp_dsi_vdo_tm_tm_ch6h", "TM_NT36672C_00" },
	{ "nt36672c_fhdp_dsi_vdo_dsc_tm_tm_ch6n", "TM_NT36672C_01" },
	{ "nt36672c_fhdp_dsi_vdo_tm_tm_kg8", "TM_NT36672C_01" },
};

extern char *mtkfb_find_lcm_driver(void);

static ssize_t tp_vendor_show(struct device *dev, struct device_attribute *a, char *buf)
{
	const char *lcm = mtkfb_find_lcm_driver();
	int i;

	for (i = 0; i < ARRAY_SIZE(tp_vendor_tbl); i++) {
		if (!strcmp(lcm, tp_vendor_tbl[i].lcm)) {
			strcpy(buf, tp_vendor_tbl[i].vendor);
			return strlen(tp_vendor_tbl[i].vendor);
		}
	}
	memcpy(buf, "unknow", 7);	/* sic: stock string */
	return 6;
}

static ssize_t tp_vendor_store(struct device *dev, struct device_attribute *a, const char *buf, size_t count)
{
	return count;
}

static DEVICE_ATTR_RW(tp_firmware_version);
static DEVICE_ATTR_RW(tp_vendor);
struct device_attribute *nvt_tpd_attrs[] = { &dev_attr_tp_firmware_version, &dev_attr_tp_vendor };
