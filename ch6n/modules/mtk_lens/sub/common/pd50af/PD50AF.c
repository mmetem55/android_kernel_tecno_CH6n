// SPDX-License-Identifier: GPL-2.0
/*
 * PD50AF "TLens" (tunable lens) driver, sub camera.
 * Reconstructed from the CH6n stock image (PD50AF_{Ioctl,Release,SetI2Cclient}_Sub, Init_TLens).
 * The client address comes from the device tree (stock never forces client->addr).
 * Position: signed 16 bit clamped to [-183, 885]; written as {0x02, hi | sign}, {0x03, lo}.
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>

#include "../../inc/lens_info.h"

#define AF_DRVNAME "PD50AF_DRV"
#define LOG_INF(format, args...) pr_debug(AF_DRVNAME " [%s] " format, __func__, ##args)

static struct i2c_client *g_pstAF_I2Cclient;
static int *g_pAF_Opened;
static spinlock_t *g_pAF_SpinLock;

static unsigned long g_u4AF_INF;
static unsigned long g_u4AF_MACRO = 1023;
static unsigned long g_u4CurrPosition;

static void tl_send(u8 a, u8 b)
{
	char buf[2] = { a, b };

	i2c_master_send(g_pstAF_I2Cclient, buf, 2);
}

static void tl_wait(unsigned int ms)
{
	while (ms--)
		udelay(1000);
}

/* stock Init_TLens(): 80 ms settle, then three pump cycles {02 00 / 03 0A} <-> {02 02 / 03 DD} */
static void Init_TLens(void)
{
	tl_wait(80);
	tl_send(0x00, 0x01);
	tl_send(0x02, 0x00);
	tl_send(0x03, 0x0A);
	udelay(5000);
	tl_wait(10);
	tl_send(0x02, 0x02);
	tl_send(0x03, 0xDD);
	udelay(5000);
	tl_wait(10);
	tl_send(0x02, 0x00);
	tl_send(0x03, 0x0A);
	udelay(5000);
	tl_wait(10);
	tl_send(0x02, 0x02);
	tl_send(0x03, 0xDD);
	udelay(5000);
	tl_wait(10);
	tl_send(0x02, 0x00);
	tl_send(0x03, 0x0A);
	udelay(5000);
}

static inline int getAFInfo(__user struct stAF_MotorInfo *pstMotorInfo)
{
	struct stAF_MotorInfo stMotorInfo;

	stMotorInfo.u4MacroPosition = g_u4AF_MACRO;
	stMotorInfo.u4InfPosition = g_u4AF_INF;
	stMotorInfo.u4CurrentPosition = g_u4CurrPosition;
	stMotorInfo.bIsSupportSR = 1;
	stMotorInfo.bIsMotorMoving = 1;
	stMotorInfo.bIsMotorOpen = (*g_pAF_Opened >= 1);
	if (copy_to_user(pstMotorInfo, &stMotorInfo, sizeof(struct stAF_MotorInfo)))
		LOG_INF("copy to user failed when getting motor information\n");
	return 0;
}

static inline int moveAF(unsigned long a_u4Position)
{
	short p = (short)a_u4Position;
	unsigned int a;
	u8 hi;

	if (p < -183)
		p = -183;
	if (p > 885)
		p = 885;
	a = p < 0 ? -p : p;
	hi = (a >> 8) & 0xFF;
	if (p < 0)
		hi |= 0x80;
	tl_send(0x02, hi);
	tl_send(0x03, a & 0xFF);
	udelay(5000);
	g_u4CurrPosition = a_u4Position;
	return 0;
}

static inline int setAFInf(unsigned long a_u4Position)
{
	spin_lock(g_pAF_SpinLock);
	g_u4AF_INF = a_u4Position;
	spin_unlock(g_pAF_SpinLock);
	return 0;
}

static inline int setAFMacro(unsigned long a_u4Position)
{
	spin_lock(g_pAF_SpinLock);
	g_u4AF_MACRO = a_u4Position;
	spin_unlock(g_pAF_SpinLock);
	return 0;
}

void PD50AF_EnbleLowPower(int enable)
{
	/* stock: empty */
}

long PD50AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command, unsigned long a_u4Param)
{
	long i4RetValue = 0;

	switch (a_u4Command) {
	case AFIOC_G_MOTORINFO:
		i4RetValue = getAFInfo((__user struct stAF_MotorInfo *)(a_u4Param));
		break;
	case AFIOC_T_MOVETO:
		i4RetValue = moveAF(a_u4Param);
		break;
	case AFIOC_T_SETINFPOS:
		i4RetValue = setAFInf(a_u4Param);
		break;
	case AFIOC_T_SETMACROPOS:
		i4RetValue = setAFMacro(a_u4Param);
		break;
	default:
		LOG_INF("No CMD\n");
		i4RetValue = -EPERM;
		break;
	}
	return i4RetValue;
}

int PD50AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	if (!g_pstAF_I2Cclient || !g_pAF_Opened)
		return 0;

	if (*g_pAF_Opened == 2)
		tl_wait(13);
	if (*g_pAF_Opened) {
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
	}
	return 0;
}

int PD50AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient, spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;

	if (*g_pAF_Opened == 1) {
		Init_TLens();
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 2;
		spin_unlock(g_pAF_SpinLock);
	}
	return 1;
}

int PD50AF_GetFileName(unsigned char *pFileName)
{
	pFileName[0] = '\0';
	return 1;
}
