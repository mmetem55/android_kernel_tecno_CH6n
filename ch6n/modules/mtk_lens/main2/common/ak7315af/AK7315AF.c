// SPDX-License-Identifier: GPL-2.0
/*
 * AK7315AF dual-address voice coil motor driver (main2).
 * Reconstructed from the CH6n stock image (AK7315AF_{Ioctl,Release,PowerDown,SetI2Cclient}_Main2).
 * Every register write goes to two i2c addresses: 0x4C and 0x14.
 * Position (10 bit): reg0 = pos >> 2, reg1 = pos << 6.  reg2: 0x00 normal, 0x20 power down.
 * PowerDown read-back loop modelled on the AK7374 driver (the writes/reads are in the stock code,
 * the retry bound is not verified).
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>

#include "../../inc/lens_info.h"

#define AF_DRVNAME "AK7315AF_DRV"
#define LOG_INF(format, args...) pr_debug(AF_DRVNAME " [%s] " format, __func__, ##args)

static const u16 af_addr[2] = { 0x4C, 0x14 };

static struct i2c_client *g_pstAF_I2Cclient;
static int *g_pAF_Opened;
static spinlock_t *g_pAF_SpinLock;

static unsigned long g_u4AF_INF;
static unsigned long g_u4AF_MACRO = 1023;
static unsigned long g_u4CurrPosition;

static int af_write(int i, u8 reg, u8 val)
{
	char buf[2] = { reg, val };

	g_pstAF_I2Cclient->addr = af_addr[i];
	return i2c_master_send(g_pstAF_I2Cclient, buf, 2);
}

static int af_read(int i, u8 reg, u8 *val)
{
	g_pstAF_I2Cclient->addr = af_addr[i];
	if (i2c_master_send(g_pstAF_I2Cclient, (char *)&reg, 1) != 1)
		return -1;
	return i2c_master_recv(g_pstAF_I2Cclient, (char *)val, 1) == 1 ? 0 : -1;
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
	int i;

	for (i = 0; i < 2; i++) {
		if (af_write(i, 0x00, (a_u4Position >> 2) & 0xFF) < 0 ||
		    af_write(i, 0x01, (a_u4Position << 6) & 0xFF) < 0) {
			LOG_INF("set I2C failed when moving the motor\n");
			return -1;
		}
	}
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

long AK7315AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command, unsigned long a_u4Param)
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

int AK7315AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	if (!g_pstAF_I2Cclient || !g_pAF_Opened)
		return 0;

	LOG_INF("Start\n");
	if (*g_pAF_Opened == 2) {
		int i;

		for (i = 0; i < 20; i++)
			udelay(1000);
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
		if (af_write(0, 0x02, 0x20) < 0)
			LOG_INF("write failed (0x4C)\n");
		udelay(3000);
		if (af_write(1, 0x02, 0x20) < 0)
			LOG_INF("write failed (0x14)\n");
	}
	LOG_INF("End\n");
	return 0;
}

int AK7315AF_PowerDown(struct i2c_client *pstAF_I2Cclient, int *pAF_Opened)
{
	int cnt = 0, i;

	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_Opened = pAF_Opened;

	if (*g_pAF_Opened == 0) {
		while (1) {
			u8 d[2] = { 0, 0 };

			for (i = 0; i < 2; i++)
				af_write(i, 0x02, 0x20);
			for (i = 0; i < 2; i++)
				af_read(i, 0x02, &d[i]);
			LOG_INF("reg2: %x %x\n", d[0], d[1]);
			if ((d[0] == 0x20 && d[1] == 0x20) || cnt == 1)
				break;
			cnt++;
		}
	}
	return 0;
}

int AK7315AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient, spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;

	if (*g_pAF_Opened == 1) {
		af_write(0, 0x02, 0x00);
		udelay(3000);
		af_write(1, 0x02, 0x00);
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 2;
		spin_unlock(g_pAF_SpinLock);
	}
	return 1;
}

int AK7315AF_GetFileName(unsigned char *pFileName)
{
	pFileName[0] = '\0';
	return 1;
}
