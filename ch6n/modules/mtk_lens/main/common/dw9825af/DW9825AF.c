// SPDX-License-Identifier: GPL-2.0
/*
 * DW9825AF voice coil motor driver.
 * Reconstructed from the CH6n stock image (DW9825AF_{Ioctl,Release,SetI2Cclient,EnbleLowPower}_Main):
 * i2c address 0x0C (0x18); 10-bit position in reg 0x00 ({0x00, pos>>2, pos<<6}); reg 0x02 low power/power down.
 * NOTE: ioctl set {AFIOC_S_SETPARA, power ctrl} of the stock Ioctl is not reproduced (unverified).
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>

#include "../../inc/lens_info.h"

#define AF_DRVNAME "DW9825AF_DRV"
#define AF_I2C_SLAVE_ADDR 0x18
#define LOG_INF(format, args...) pr_debug(AF_DRVNAME " [%s] " format, __func__, ##args)

static struct i2c_client *g_pstAF_I2Cclient;
static int *g_pAF_Opened;
static spinlock_t *g_pAF_SpinLock;

static unsigned long g_u4AF_INF;
static unsigned long g_u4AF_MACRO = 1023;
static unsigned long g_u4CurrPosition;

static int af_send3(u8 a, u8 b, u8 c)
{
	char buf[3] = { a, b, c };

	g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR >> 1;
	return i2c_master_send(g_pstAF_I2Cclient, buf, 3);
}

static void initAF(void)
{
	char c1[2] = { 0x04, 0x01 };
	char c2[2] = { 0x02, 0x00 };

	g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR >> 1;
	i2c_master_send(g_pstAF_I2Cclient, c1, 2);
	udelay(3000);
	i2c_master_send(g_pstAF_I2Cclient, c2, 2);
	udelay(1000);
	spin_lock(g_pAF_SpinLock);
	*g_pAF_Opened = 2;
	spin_unlock(g_pAF_SpinLock);
}

static inline int getAFInfo(__user struct stAF_MotorInfo *pstMotorInfo)
{
	struct stAF_MotorInfo stMotorInfo;

	stMotorInfo.u4MacroPosition = g_u4AF_MACRO;
	stMotorInfo.u4InfPosition = g_u4AF_INF;
	stMotorInfo.u4CurrentPosition = g_u4CurrPosition;
	stMotorInfo.bIsSupportSR = 1;
	stMotorInfo.bIsMotorMoving = 1;
	if (*g_pAF_Opened >= 1)
		stMotorInfo.bIsMotorOpen = 1;
	else
		stMotorInfo.bIsMotorOpen = 0;
	if (copy_to_user(pstMotorInfo, &stMotorInfo, sizeof(struct stAF_MotorInfo)))
		LOG_INF("copy to user failed when getting motor information\n");
	return 0;
}

static inline int moveAF(unsigned long a_u4Position)
{
	if (!a_u4Position)
		a_u4Position = 512;	/* stock: 0 means rest position */
	if (af_send3(0x00, (a_u4Position >> 2) & 0xFF, (a_u4Position << 6) & 0xFF) < 0) {
		LOG_INF("set I2C failed when moving the motor\n");
		return -1;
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

/* reg 0x02: 0x20 = low power, 0x00 = normal */
void DW9825AF_EnbleLowPower(int enable)
{
	char buf[2] = { 0x02, enable ? 0x20 : 0x00 };

	if (!g_pstAF_I2Cclient)
		return;
	g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR >> 1;
	i2c_master_send(g_pstAF_I2Cclient, buf, 2);
}

long DW9825AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command, unsigned long a_u4Param)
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

int DW9825AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	if (!g_pstAF_I2Cclient || !g_pAF_Opened)
		return 0;

	if (*g_pAF_Opened == 2) {
		int i;

		af_send3(0x00, 0x80, 0x00);	/* rest position */
		for (i = 0; i < 12; i++)
			udelay(1000);
	}
	if (*g_pAF_Opened) {
		char pd[2] = { 0x02, 0x01 };

		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
		udelay(1000);
		g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR >> 1;
		i2c_master_send(g_pstAF_I2Cclient, pd, 2);	/* power down */
	}
	return 0;
}

int DW9825AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient, spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;
	initAF();
	return 1;
}

int DW9825AF_GetFileName(unsigned char *pFileName)
{
	pFileName[0] = '\0';
	return 1;
}
