// SPDX-License-Identifier: GPL-2.0
/*
 * DW9841AF voice coil motor driver (main2).
 * Reconstructed from the CH6n stock image (DW9841AF_{Ioctl,Release,SetI2Cclient}_Main2, RamWrite32A):
 * i2c 7-bit address 0x72, 16-bit register + 16-bit data, big endian: {reg_hi, reg_lo, data_hi, data_lo}.
 * Position register 0x70C1.  The debug reads of regs 0x7000..0x7002 done by the stock init are kept.
 */
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>

#include "../../inc/lens_info.h"

#define AF_DRVNAME "DW9841AF_DRV"
#define AF_I2C_ADDR7 0x72
#define LOG_INF(format, args...) pr_debug(AF_DRVNAME " [%s] " format, __func__, ##args)

static struct i2c_client *g_pstAF_I2Cclient;
static int *g_pAF_Opened;
static spinlock_t *g_pAF_SpinLock;

static unsigned long g_u4AF_INF;
static unsigned long g_u4AF_MACRO = 1023;
static unsigned long g_u4CurrPosition;

static int RamWrite32A(u16 reg, u16 val)
{
	char buf[4] = { reg >> 8, reg & 0xFF, val >> 8, val & 0xFF };

	g_pstAF_I2Cclient->addr = AF_I2C_ADDR7;
	return i2c_master_send(g_pstAF_I2Cclient, buf, 4);
}

static int RamRead32A(u16 reg, u16 *val)
{
	char r[2] = { reg >> 8, reg & 0xFF };
	char d[2] = { 0, 0 };

	g_pstAF_I2Cclient->addr = AF_I2C_ADDR7;
	if (i2c_master_send(g_pstAF_I2Cclient, r, 2) != 2 || i2c_master_recv(g_pstAF_I2Cclient, d, 2) != 2)
		return -1;
	*val = (d[0] << 8) | d[1];
	return 0;
}

static void wait_ms(unsigned int ms)
{
	while (ms--)
		udelay(1000);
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
	if (RamWrite32A(0x70C1, a_u4Position & 0xFFFF) < 0) {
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

long DW9841AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command, unsigned long a_u4Param)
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

int DW9841AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	if (!g_pstAF_I2Cclient || !g_pAF_Opened)
		return 0;

	if (*g_pAF_Opened == 2) {
		RamWrite32A(0x70C1, 0x0200);	/* rest position 512 */
		wait_ms(23);
		RamWrite32A(0xD001, 0x0000);
		udelay(4000);
		RamWrite32A(0xD002, 0x0000);
		wait_ms(12);
	}
	if (*g_pAF_Opened) {
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
	}
	return 0;
}

int DW9841AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient, spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	u16 v;

	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;

	if (*g_pAF_Opened == 1) {
		wait_ms(10);
		RamWrite32A(0xD002, 0x0001);
		udelay(4000);
		RamWrite32A(0xD001, 0x0001);
		wait_ms(100);
		RamWrite32A(0xEBF1, 0x56FA);
		RamRead32A(0x7000, &v);
		RamRead32A(0x7001, &v);
		RamRead32A(0x7002, &v);
		wait_ms(20);
		RamWrite32A(0x7012, 0x0001);
		RamWrite32A(0x7011, 0x0001);
		wait_ms(10);
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 2;
		spin_unlock(g_pAF_SpinLock);
	}
	return 1;
}

int DW9841AF_GetFileName(unsigned char *pFileName)
{
	pFileName[0] = '\0';
	return 1;
}
