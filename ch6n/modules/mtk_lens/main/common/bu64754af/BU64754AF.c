// SPDX-License-Identifier: GPL-2.0
/*
 * BU64754AF voice coil motor driver.
 * Reconstructed from the CH6n stock image (BU64754AF_{Ioctl,Release,SetI2Cclient,EnbleLowPower}_Main):
 * i2c address 0x76 (0xEC), 3-byte register writes.
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>

#include "../../inc/lens_info.h"

#define AF_DRVNAME "BU64754AF_DRV"
#define AF_I2C_SLAVE_ADDR 0xEC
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

/* stock: probes reg 0xF7 with i2c_transfer (result unused), then init writes and Opened = 2 */
static void initAF(void)
{
	u8 reg = 0xF7, rd[2] = { 0 };
	struct i2c_msg msg[2] = {
		{ .addr = AF_I2C_SLAVE_ADDR >> 1, .flags = 0, .len = 1, .buf = &reg },
		{ .addr = AF_I2C_SLAVE_ADDR >> 1, .flags = I2C_M_RD, .len = 2, .buf = rd },
	};

	i2c_transfer(g_pstAF_I2Cclient->adapter, msg, 2);
	af_send3(0x40, 0x11, 0x11);
	af_send3(0x45, 0x00, 0x02);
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
	if (af_send3(0x45, (a_u4Position >> 8) & 0xFF, a_u4Position & 0xFF) < 0) {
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

/* stock: low-power enable command */
void BU64754AF_EnbleLowPower(int enable)
{
	if (g_pstAF_I2Cclient && enable)
		af_send3(0x07, 0x80, 0x00);
}

long BU64754AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command, unsigned long a_u4Param)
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

int BU64754AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	if (!g_pstAF_I2Cclient || !g_pAF_Opened)
		return 0;

	if (*g_pAF_Opened == 2) {
		int i;

		af_send3(0x45, 0x02, 0x00);	/* rest position 512 */
		for (i = 0; i < 12; i++)
			udelay(1000);
	}
	if (*g_pAF_Opened) {
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
		udelay(1000);
		af_send3(0x07, 0x00, 0x00);	/* power down */
	}
	return 0;
}

int BU64754AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient, spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;
	initAF();
	return 1;
}

int BU64754AF_GetFileName(unsigned char *pFileName)
{
	pFileName[0] = '\0';
	return 1;
}
