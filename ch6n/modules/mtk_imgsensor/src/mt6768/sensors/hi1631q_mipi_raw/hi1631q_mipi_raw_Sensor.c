/*
 * Copyright (C) 2016 MediaTek Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See http://www.gnu.org/licenses/gpl-2.0.html for more details.
 */

/*****************************************************************************
 *
 * Filename:
 * ---------
 *	 HI1631Qmipi_Sensor.c
 *
 * Project:
 * --------
 *	 MTK SOP
 *
 * Description:
 * ------------
 *	 Source code of Sensor driver
 *
 *
 *------------------------------------------------------------------------------
 * Upper this line, this part is controlled by CC/CQ. DO NOT MODIFY!!
 *============================================================================
 ****************************************************************************/
#define PFX "HI1631Q_camera_sensor"
#undef pr_fmt
#define pr_fmt(fmt) PFX "[%s] " fmt, __func__


#include <linux/videodev2.h>
#include <linux/i2c.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/atomic.h>
#include <linux/types.h>

#include "kd_camera_typedef.h"
#include "kd_imgsensor.h"
#include "kd_imgsensor_define.h"
#include "kd_imgsensor_errcode.h"

#include "hi1631qmipiraw_Sensor.h"

#define USE_BURST_MODE 1

#define FOUR_CELL_QSC_START 0x0e00
#define FOUR_CELL_QSC_END 0x0fdf
#define FOUR_CELL_QSC_CHECKSUM 0x0fe1
#define FOUR_CELL_QSC_SIZE 480

#define DEVICE_VERSION_HI1634    "hi1634"
static kal_uint8 deviceInfo_register_value = 0x00;


//#define I2C_BUFFER_LEN 255 /* trans# max is 255, each 3 bytes */

#if USE_BURST_MODE
static kal_uint16 hi1631q_table_write_cmos_sensor(
		kal_uint16 * para, kal_uint32 len);
#endif
static DEFINE_SPINLOCK(imgsensor_drv_lock);


static struct imgsensor_info_struct imgsensor_info = {
	.sensor_id = HI1631Q_SENSOR_ID,
	.checksum_value = 0,
	.pre = {
		.pclk = 640000000,
		.linelength = 5696,
		.framelength = 3745,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 2320,
		.grabwindow_height = 1744,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 300,
		.mipi_pixel_rate = 339200000,
	},
	.cap = {
		.pclk = 640000000,
		.linelength = 5696,
		.framelength = 3745,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 4640,
		.grabwindow_height = 3488,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 300,
		.mipi_pixel_rate = 678400000,
	},
	.normal_video = {
		.pclk = 640000000,
		.linelength = 5696,
		.framelength = 3745,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 2320,
		.grabwindow_height = 1744,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 300,
		.mipi_pixel_rate = 339200000,
	},
	.hs_video = {
		.pclk = 640000000,
		.linelength = 5696,
		.framelength = 936,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 1280,
		.grabwindow_height = 720,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 1200,
		.mipi_pixel_rate = 339200000,
	},
	.slim_video = {
		.pclk = 640000000,
		.linelength = 5696,
		.framelength = 936,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 1280,
		.grabwindow_height = 720,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 1200,
		.mipi_pixel_rate = 339200000,
	},
	.custom1 = {
		.pclk = 640000000,
		.linelength = 10416,
		.framelength = 4096,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 4640,
		.grabwindow_height = 3488,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 150,
		.mipi_pixel_rate = 678400000,
	},
	.custom2 = {
		.pclk = 640000000,
		.linelength = 10416,
		.framelength = 4096,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 4640,
		.grabwindow_height = 3488,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 150,
		.mipi_pixel_rate = 678400000,
	},
	.custom3 = {
		.pclk = 640000000,
		.linelength = 10416,
		.framelength = 4096,
		.startx = 0,
		.starty = 0,
		.grabwindow_width = 4640,
		.grabwindow_height = 3488,
		.mipi_data_lp2hs_settle_dc = 85,
		.max_framerate = 150,
		.mipi_pixel_rate = 678400000,
	},
	.margin = 4,
	.min_shutter = 4,
	.max_frame_length = 0xFFFF,
	.ae_shut_delay_frame = 0,
	.ae_sensor_gain_delay_frame = 0,
	.ae_ispGain_delay_frame = 2,
	.ihdr_support = 0,
	.ihdr_le_firstline = 0,
	.sensor_mode_num = 5,
	.cap_delay_frame = 2,
	.pre_delay_frame = 2,
	.video_delay_frame = 2,
	.hs_video_delay_frame = 2,
	.slim_video_delay_frame = 2,
	.custom1_delay_frame = 2,
	.custom2_delay_frame = 2,
	.custom3_delay_frame = 2,
	.isp_driving_current = ISP_DRIVING_6MA,
	.sensor_interface_type = SENSOR_INTERFACE_TYPE_MIPI,
	.mipi_sensor_type = MIPI_OPHY_NCSI2,
	.mipi_settle_delay_mode = MIPI_SETTLEDELAY_AUTO,
	.sensor_output_dataformat = SENSOR_OUTPUT_FORMAT_RAW_Gr,
	.mclk = 24,
	.mipi_lane_num = SENSOR_MIPI_4_LANE,
	.i2c_addr_table = {0x40, 0xff},
	.i2c_speed = 400,
};

static struct imgsensor_struct imgsensor = {
	.mirror = IMAGE_NORMAL,	/* mirrorflip information */
	.sensor_mode = IMGSENSOR_MODE_INIT,
	/* IMGSENSOR_MODE enum value,record current sensor mode,such as:
	 * INIT, Preview, Capture, Video,High Speed Video, Slim Video
	 */
	.shutter = 0x100,	/* current shutter */
	.gain = 0xe0,		/* current gain */
	.dummy_pixel = 0,	/* current dummypixel */
	.dummy_line = 0,	/* current dummyline */
	.current_fps = 300,
	.autoflicker_en = KAL_FALSE,
	.test_pattern = KAL_FALSE,
	.current_scenario_id = MSDK_SCENARIO_ID_CAMERA_PREVIEW,
	.ihdr_mode = 0, /* sensor need support LE, SE with HDR feature */
	.i2c_write_id = 0x40, /* record current sensor's i2c write id */
};


/* Sensor output window information */
static struct SENSOR_WINSIZE_INFO_STRUCT imgsensor_winsize_info[8] = {
	{ 4672, 3512, 0, 8, 4672, 3496, 2336, 1748, 8, 2, 2320, 1744, 0, 0, 2320, 1744 },
	{ 4672, 3512, 0, 10, 4672, 3492, 4672, 3492, 16, 2, 4640, 3488, 0, 0, 4640, 3488 },
	{ 4672, 3512, 0, 8, 4672, 3496, 2336, 1748, 8, 2, 2320, 1744, 0, 0, 2320, 1744 },
	{ 4672, 3512, 0, 1032, 4672, 1448, 2336, 724, 528, 2, 1280, 720, 0, 0, 1280, 720 },
	{ 4672, 3512, 0, 1032, 4672, 1448, 2336, 724, 528, 2, 1280, 720, 0, 0, 1280, 720 },
	{ 4672, 3512, 0, 10, 4672, 3492, 4672, 3492, 16, 2, 4640, 3488, 0, 0, 4640, 3488 },
	{ 4672, 3512, 0, 10, 4672, 3492, 4672, 3492, 16, 2, 4640, 3488, 0, 0, 4640, 3488 },
	{ 4672, 3512, 0, 10, 4672, 3492, 4672, 3492, 16, 2, 4640, 3488, 0, 0, 4640, 3488 },
};


static void write_cmos_sensor(kal_uint16 addr, kal_uint16 para)
{
	char pusendcmd[4] = {(char)(addr >> 8), (char)(addr & 0xFF),
			     (char)(para >> 8), (char)(para & 0xFF)};

	/*kdSetI2CSpeed(imgsensor_info.i2c_speed);*/
	/* Add this func to set i2c speed by each sensor */
	iWriteRegI2C(pusendcmd, 4, imgsensor.i2c_write_id);
}

static kal_uint16 read_cmos_sensor_8(kal_uint16 addr)
{
	kal_uint16 get_byte = 0;
	char pusendcmd[2] = {(char)(addr >> 8), (char)(addr & 0xFF) };

	iReadRegI2C(pusendcmd, 2, (u8 *)&get_byte, 1, imgsensor.i2c_write_id);
	return get_byte;
}

static void write_cmos_sensor_8(kal_uint16 addr, kal_uint8 para)
{
	char pusendcmd[3] = {(char)(addr >> 8), (char)(addr & 0xFF),
			(char)(para & 0xFF)};

	iWriteRegI2C(pusendcmd, 3, imgsensor.i2c_write_id);
}

static void set_dummy(void)
{
	pr_debug("dummyline = %d, dummypixels = %d\n",
		imgsensor.dummy_line, imgsensor.dummy_pixel);
	write_cmos_sensor(0x020e, imgsensor.frame_length & 0xFFFF);
	write_cmos_sensor(0x0206, imgsensor.line_length / 8);

}	/*	set_dummy  */

static kal_uint32 return_sensor_id(void)
{
	return ((read_cmos_sensor_8(0x0716) << 8) | read_cmos_sensor_8(0x0717));

}

static void set_max_framerate(UINT16 framerate, kal_bool min_framelength_en)
{
	/*kal_int16 dummy_line;*/
	kal_uint32 frame_length = imgsensor.frame_length;

	pr_debug("framerate = %d, min framelength should enable %d\n", framerate, min_framelength_en);

	frame_length = imgsensor.pclk / framerate * 10 / imgsensor.line_length;
	spin_lock(&imgsensor_drv_lock);
	if (frame_length >= imgsensor.min_frame_length)
		imgsensor.frame_length = frame_length;
	else
		imgsensor.frame_length = imgsensor.min_frame_length;

	imgsensor.dummy_line =
			imgsensor.frame_length - imgsensor.min_frame_length;

	if (imgsensor.frame_length > imgsensor_info.max_frame_length) {
		imgsensor.frame_length = imgsensor_info.max_frame_length;
		imgsensor.dummy_line =
			imgsensor.frame_length - imgsensor.min_frame_length;
	}
	if (min_framelength_en)
		imgsensor.min_frame_length = imgsensor.frame_length;
	spin_unlock(&imgsensor_drv_lock);
	set_dummy();
}	/*	set_max_framerate  */

static void write_shutter(kal_uint32 shutter)
{
	kal_uint16 realtime_fps = 0;

	spin_lock(&imgsensor_drv_lock);
	if (shutter > imgsensor.min_frame_length - imgsensor_info.margin)
		imgsensor.frame_length = shutter + imgsensor_info.margin;
	else
		imgsensor.frame_length = imgsensor.min_frame_length;
	if (imgsensor.frame_length > imgsensor_info.max_frame_length)
		imgsensor.frame_length = imgsensor_info.max_frame_length;
	spin_unlock(&imgsensor_drv_lock);
	if (shutter < imgsensor_info.min_shutter)
		shutter = imgsensor_info.min_shutter;

	if (imgsensor.autoflicker_en) {
		realtime_fps = imgsensor.pclk / imgsensor.line_length * 10
				/ imgsensor.frame_length;
		if (realtime_fps >= 297 && realtime_fps <= 305)
			set_max_framerate(296, 0);
		else if (realtime_fps >= 147 && realtime_fps <= 150)
			set_max_framerate(146, 0);
		else {
			/* Extend frame length */

			write_cmos_sensor(0x020e, imgsensor.frame_length);
		}
	} else {
		/* Extend frame length*/

		write_cmos_sensor(0x020e, imgsensor.frame_length);
	}

	/* Update Shutter */
	write_cmos_sensor_8(0x020D, (shutter & 0xFF0000) >> 16);
	write_cmos_sensor(0x020A, shutter);

	pr_debug("frame_length = %d , shutter = %d \n", imgsensor.frame_length, shutter);

}	/*	write_shutter  */

/*************************************************************************
 * FUNCTION
 *	set_shutter
 *
 * DESCRIPTION
 *	This function set e-shutter of sensor to change exposure time.
 *
 * PARAMETERS
 *	iShutter : exposured lines
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static void set_shutter(kal_uint32 shutter)
{
	unsigned long flags;

	spin_lock_irqsave(&imgsensor_drv_lock, flags);
	imgsensor.shutter = shutter;
	spin_unlock_irqrestore(&imgsensor_drv_lock, flags);

	write_shutter(shutter);
} /* set_shutter */


/*************************************************************************
 * FUNCTION
 *	set_shutter_frame_length
 *
 * DESCRIPTION
 *	for frame & 3A sync
 *
 *************************************************************************/
static void set_shutter_frame_length(kal_uint16 shutter,
				     kal_uint16 frame_length,
				     kal_bool auto_extend_en)
{
	unsigned long flags;
	kal_uint16 realtime_fps = 0;
	kal_int32 dummy_line = 0;

	spin_lock_irqsave(&imgsensor_drv_lock, flags);
	imgsensor.shutter = shutter;
	spin_unlock_irqrestore(&imgsensor_drv_lock, flags);

	spin_lock(&imgsensor_drv_lock);
	/* Change frame time */
	if (frame_length > 1)
		dummy_line = frame_length - imgsensor.frame_length;

	imgsensor.frame_length = imgsensor.frame_length + dummy_line;

	if (shutter > imgsensor.frame_length - imgsensor_info.margin)
		imgsensor.frame_length = shutter + imgsensor_info.margin;

	if (imgsensor.frame_length > imgsensor_info.max_frame_length)
		imgsensor.frame_length = imgsensor_info.max_frame_length;
	spin_unlock(&imgsensor_drv_lock);
	shutter = (shutter < imgsensor_info.min_shutter)
			? imgsensor_info.min_shutter : shutter;
	shutter =
	(shutter > (imgsensor_info.max_frame_length - imgsensor_info.margin))
		? (imgsensor_info.max_frame_length - imgsensor_info.margin)
		: shutter;

	if (imgsensor.autoflicker_en) {
		realtime_fps = imgsensor.pclk / imgsensor.line_length * 10 /
				imgsensor.frame_length;
		if (realtime_fps >= 297 && realtime_fps <= 305)
			set_max_framerate(296, 0);
		else if (realtime_fps >= 147 && realtime_fps <= 150)
			set_max_framerate(146, 0);
		else {
			/* Extend frame length */
			write_cmos_sensor(0x020e, imgsensor.frame_length);
		}
	} else {
		/* Extend frame length */
			write_cmos_sensor(0x020e, imgsensor.frame_length);
	}

	/* Update Shutter */
	write_cmos_sensor_8(0x020D, (shutter & 0xFF0000) >> 16 );
	write_cmos_sensor(0x020A, shutter);

    pr_debug("frame_length = %d , shutter = %d \n", imgsensor.frame_length, shutter);

}	/* set_shutter_frame_length */

static kal_uint16 gain2reg(const kal_uint16 gain)
{
    kal_uint16 reg_gain = 0x0000;
    reg_gain = gain / 4 - 16;

    return (kal_uint16)reg_gain;
}

/*************************************************************************
 * FUNCTION
 *	set_gain
 *
 * DESCRIPTION
 *	This function is to set global gain to sensor.
 *
 * PARAMETERS
 *	iGain : sensor global gain(base: 0x40)
 *
 * RETURNS
 *	the actually gain set to sensor.
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint16 set_gain(kal_uint16 gain)
{
	kal_uint16 reg_gain, max_gain = 16 * BASEGAIN;

	if (gain < BASEGAIN || gain > max_gain) {
		pr_debug("Error max gain setting: %d\n", max_gain);

		if (gain < BASEGAIN)
			gain = BASEGAIN;
		else if (gain > max_gain)
			gain = max_gain;
	}

	reg_gain = gain2reg(gain);
	spin_lock(&imgsensor_drv_lock);
	imgsensor.gain = reg_gain;
	spin_unlock(&imgsensor_drv_lock);
	pr_debug("gain = %d, reg_gain = 0x%x, max_gain:0x%x\n ",
		gain, reg_gain, max_gain);

	reg_gain = reg_gain & 0x00FF;
	write_cmos_sensor_8(0x0213, reg_gain);

	return gain;
} /* set_gain */

/*
static void set_mirror_flip(kal_uint8 image_mirror)
{
	pr_debug("image_mirror = %d", image_mirror);

	switch (image_mirror) {
	case IMAGE_NORMAL:
		write_cmos_sensor(0x0000, 0x0000);
		break;
	case IMAGE_H_MIRROR:
		write_cmos_sensor(0x0000, 0x0100);

		break;
	case IMAGE_V_MIRROR:
		write_cmos_sensor(0x0000, 0x0200);

		break;
	case IMAGE_HV_MIRROR:
		write_cmos_sensor(0x0000, 0x0300);

		break;
	default:
		pr_debug("Error image_mirror setting");
		break;
	}

}
*/

static kal_uint32 streaming_control(kal_bool enable)
{
	pr_debug("streaming_enable(0=Sw Standby,1=streaming): %d\n", enable);

	if (enable)
		write_cmos_sensor(0x0b00, 0x0100); // stream on
	else
		write_cmos_sensor(0x0b00, 0x0000); // stream off

	mdelay(10);
	return ERROR_NONE;
}

#if USE_BURST_MODE
#define I2C_BUFFER_LEN 1020 /* trans# max is 255, each 3 bytes */
static kal_uint16 hi1631q_table_write_cmos_sensor(kal_uint16 *para,
						 kal_uint32 len)
{
	char puSendCmd[I2C_BUFFER_LEN];
	kal_uint32 tosend, IDX;
	kal_uint16 addr = 0, addr_last = 0, data;
	int ret = 0;
	int retry_cnt = 0;

	tosend = 0;
	IDX = 0;

	while (len > IDX) {
		addr = para[IDX];

		{
			puSendCmd[tosend++] = (char)(addr >> 8);
			puSendCmd[tosend++] = (char)(addr & 0xFF);
			data = para[IDX + 1];
			puSendCmd[tosend++] = (char)(data >> 8);
			puSendCmd[tosend++] = (char)(data & 0xFF);
			IDX += 2;
			addr_last = addr;

		}
		/* Write when remain buffer size is less than 3 bytes
		 * or reach end of data
		 */
		if ((I2C_BUFFER_LEN - tosend) < 4
			|| IDX == len || addr != addr_last) {
			ret = iBurstWriteReg_multi(puSendCmd,
						tosend,
						imgsensor.i2c_write_id,
						4,
						imgsensor_info.i2c_speed);

			if( ret < 0 )
			{
				while(ret < 0 ){
					ret = iBurstWriteReg_multi(puSendCmd,
							tosend,
							imgsensor.i2c_write_id,
							4,
							imgsensor_info.i2c_speed);
					retry_cnt++;

					if( retry_cnt >3 )
					{
						retry_cnt =0 ;
						break;
					}
				}
			}

			tosend = 0;
		}
	}
	return 0;
}
#endif

// Hi1634Q_2.0.8.9_gain_cal_1696Mbps_20191125
static kal_uint16 hi1631q_init_setting[] = {
/* init 527 pairs (stock Image) */
0x2000, 0x2000,
0x2002, 0x23EB,
0x2004, 0x0170,
0x2006, 0x40B2,
0x2008, 0xF27A,
0x200A, 0x8246,
0x200C, 0x40B2,
0x200E, 0xF038,
0x2010, 0x827A,
0x2012, 0x40B2,
0x2014, 0xF0C2,
0x2016, 0x8266,
0x2018, 0x40B2,
0x201A, 0xF10A,
0x201C, 0x8244,
0x201E, 0x40B2,
0x2020, 0xFE00,
0x2022, 0x826E,
0x2024, 0x40B2,
0x2026, 0xF162,
0x2028, 0x825A,
0x202A, 0x40B2,
0x202C, 0xF13E,
0x202E, 0x8282,
0x2030, 0x40B2,
0x2032, 0xF178,
0x2034, 0x8286,
0x2036, 0x4130,
0x2038, 0x120B,
0x203A, 0x430B,
0x203C, 0x1292,
0x203E, 0xB064,
0x2040, 0x430C,
0x2042, 0x4C0F,
0x2044, 0x5F0F,
0x2046, 0x5F0F,
0x2048, 0x4C0E,
0x204A, 0x5E0E,
0x204C, 0x5E0F,
0x204E, 0x5E0F,
0x2050, 0x5E0F,
0x2052, 0x9F92,
0x2054, 0x84A8,
0x2056, 0x842A,
0x2058, 0x2803,
0x205A, 0x531C,
0x205C, 0x922C,
0x205E, 0x2BF1,
0x2060, 0x4C0D,
0x2062, 0x5D0D,
0x2064, 0x5D0D,
0x2066, 0x4C0F,
0x2068, 0x5F0F,
0x206A, 0x5F0D,
0x206C, 0x5F0D,
0x206E, 0x5F0D,
0x2070, 0x503D,
0x2072, 0x84AA,
0x2074, 0x430C,
0x2076, 0x4C0F,
0x2078, 0x5F0F,
0x207A, 0x5D0F,
0x207C, 0x4F2E,
0x207E, 0xF03E,
0x2080, 0x0100,
0x2082, 0x4FEC,
0x2084, 0x066A,
0x2086, 0xDE0B,
0x2088, 0x531C,
0x208A, 0xC312,
0x208C, 0x100B,
0x208E, 0x922C,
0x2090, 0x2BF2,
0x2092, 0x4B0F,
0x2094, 0xC312,
0x2096, 0x100F,
0x2098, 0x110F,
0x209A, 0x110F,
0x209C, 0x110F,
0x209E, 0xDF4B,
0x20A0, 0x4BC2,
0x20A2, 0x06CD,
0x20A4, 0x4292,
0x20A6, 0x066A,
0x20A8, 0x06DE,
0x20AA, 0x4292,
0x20AC, 0x066C,
0x20AE, 0x06E0,
0x20B0, 0x430D,
0x20B2, 0x403E,
0x20B4, 0x000C,
0x20B6, 0x403F,
0x20B8, 0x8550,
0x20BA, 0x1292,
0x20BC, 0x824E,
0x20BE, 0x413B,
0x20C0, 0x4130,
0x20C2, 0x120B,
0x20C4, 0x4F0B,
0x20C6, 0xB3D2,
0x20C8, 0x0240,
0x20CA, 0x2406,
0x20CC, 0x4292,
0x20CE, 0x020E,
0x20D0, 0x7316,
0x20D2, 0x4292,
0x20D4, 0x0210,
0x20D6, 0x7318,
0x20D8, 0x4B0F,
0x20DA, 0x1292,
0x20DC, 0xB050,
0x20DE, 0x425F,
0x20E0, 0x0265,
0x20E2, 0xF35F,
0x20E4, 0x9FCB,
0x20E6, 0x8472,
0x20E8, 0x240E,
0x20EA, 0x4B0F,
0x20EC, 0x5F0F,
0x20EE, 0x5F0F,
0x20F0, 0x5F0F,
0x20F2, 0x4B0E,
0x20F4, 0x5E0E,
0x20F6, 0x5E0E,
0x20F8, 0x5E0F,
0x20FA, 0x421E,
0x20FC, 0x8422,
0x20FE, 0x8EAF,
0x2100, 0x7544,
0x2102, 0x5EAF,
0x2104, 0x7546,
0x2106, 0x413B,
0x2108, 0x4130,
0x210A, 0x1292,
0x210C, 0xB02E,
0x210E, 0x425F,
0x2110, 0x846D,
0x2112, 0xD25F,
0x2114, 0x846E,
0x2116, 0xF37F,
0x2118, 0x4F82,
0x211A, 0x7122,
0x211C, 0x93C2,
0x211E, 0x83F8,
0x2120, 0x240D,
0x2122, 0x4292,
0x2124, 0x7316,
0x2126, 0x8484,
0x2128, 0x4292,
0x212A, 0x7318,
0x212C, 0x8486,
0x212E, 0x4392,
0x2130, 0x7F0C,
0x2132, 0x4392,
0x2134, 0x7F10,
0x2136, 0x413F,
0x2138, 0x4030,
0x213A, 0xB244,
0x213C, 0x4130,
0x213E, 0x4292,
0x2140, 0x731A,
0x2142, 0x130A,
0x2144, 0x93C2,
0x2146, 0x846D,
0x2148, 0x2403,
0x214A, 0xD0F2,
0x214C, 0x0010,
0x214E, 0x0205,
0x2150, 0x12B0,
0x2152, 0xF284,
0x2154, 0x93C2,
0x2156, 0x846D,
0x2158, 0x2403,
0x215A, 0xF0F2,
0x215C, 0xFFEF,
0x215E, 0x0205,
0x2160, 0x4130,
0x2162, 0xB3D2,
0x2164, 0x0600,
0x2166, 0x2403,
0x2168, 0xD3D2,
0x216A, 0x0601,
0x216C, 0x3C02,
0x216E, 0xC3D2,
0x2170, 0x0601,
0x2172, 0x1292,
0x2174, 0xB044,
0x2176, 0x4130,
0x2178, 0x120B,
0x217A, 0x120A,
0x217C, 0x1209,
0x217E, 0x1208,
0x2180, 0x1207,
0x2182, 0x1206,
0x2184, 0xB0F2,
0x2186, 0x0040,
0x2188, 0x0B05,
0x218A, 0x246E,
0x218C, 0xB2F2,
0x218E, 0x0B05,
0x2190, 0x2469,
0x2192, 0x432A,
0x2194, 0x4308,
0x2196, 0x4259,
0x2198, 0x0605,
0x219A, 0xD392,
0x219C, 0x7A12,
0x219E, 0x4217,
0x21A0, 0x0428,
0x21A2, 0x4216,
0x21A4, 0x042A,
0x21A6, 0x8706,
0x21A8, 0x0B00,
0x21AA, 0x7304,
0x21AC, 0x0000,
0x21AE, 0xE279,
0x21B0, 0x49C2,
0x21B2, 0x0605,
0x21B4, 0x0800,
0x21B6, 0x7A10,
0x21B8, 0x421F,
0x21BA, 0x7100,
0x21BC, 0x870F,
0x21BE, 0x4382,
0x21C0, 0x0412,
0x21C2, 0x9F06,
0x21C4, 0x281C,
0x21C6, 0x9382,
0x21C8, 0x7106,
0x21CA, 0x2419,
0x21CC, 0x425B,
0x21CE, 0x8470,
0x21D0, 0xFF4B,
0x21D2, 0x434D,
0x21D4, 0x9382,
0x21D6, 0x8430,
0x21D8, 0x2412,
0x21DA, 0x421C,
0x21DC, 0x8434,
0x21DE, 0x4D4F,
0x21E0, 0x4F0E,
0x21E2, 0x5E0E,
0x21E4, 0x5E0F,
0x21E6, 0x5F0F,
0x21E8, 0x5C0F,
0x21EA, 0x4F6F,
0x21EC, 0xF25F,
0x21EE, 0x8470,
0x21F0, 0x9B4F,
0x21F2, 0x2428,
0x21F4, 0x535D,
0x21F6, 0x4D4F,
0x21F8, 0x921F,
0x21FA, 0x8430,
0x21FC, 0x2BF0,
0x21FE, 0x403B,
0x2200, 0x823E,
0x2202, 0x480F,
0x2204, 0x5F0F,
0x2206, 0x580F,
0x2208, 0x5F0F,
0x220A, 0x503F,
0x220C, 0x8550,
0x220E, 0x403D,
0x2210, 0x0003,
0x2212, 0x403E,
0x2214, 0x0412,
0x2216, 0x12AB,
0x2218, 0x5318,
0x221A, 0xF038,
0x221C, 0x0003,
0x221E, 0x4A0F,
0x2220, 0x5F0F,
0x2222, 0x5A0F,
0x2224, 0x5F0F,
0x2226, 0x503F,
0x2228, 0x8550,
0x222A, 0x403D,
0x222C, 0x0003,
0x222E, 0x4F0E,
0x2230, 0x403F,
0x2232, 0x042E,
0x2234, 0x12AB,
0x2236, 0x531A,
0x2238, 0xF03A,
0x223A, 0x0003,
0x223C, 0x9382,
0x223E, 0x7112,
0x2240, 0x27B3,
0x2242, 0x3C14,
0x2244, 0x403D,
0x2246, 0x0412,
0x2248, 0x4E0F,
0x224A, 0x5F0F,
0x224C, 0x5E0F,
0x224E, 0x4C0E,
0x2250, 0x5F0E,
0x2252, 0x434F,
0x2254, 0x4EBD,
0x2256, 0x0000,
0x2258, 0x532D,
0x225A, 0x535F,
0x225C, 0x907F,
0x225E, 0x0003,
0x2260, 0x2BF9,
0x2262, 0x3FCD,
0x2264, 0x430A,
0x2266, 0x3F96,
0x2268, 0x1292,
0x226A, 0xB070,
0x226C, 0x4136,
0x226E, 0x4137,
0x2270, 0x4138,
0x2272, 0x4139,
0x2274, 0x413A,
0x2276, 0x413B,
0x2278, 0x4130,
0x227A, 0x43C2,
0x227C, 0x0700,
0x227E, 0x1292,
0x2280, 0xB030,
0x2282, 0x4130,
0x2284, 0x422D,
0x2286, 0x403E,
0x2288, 0xF298,
0x228A, 0x403F,
0x228C, 0x83D6,
0x228E, 0x12B0,
0x2290, 0xB75C,
0x2292, 0x1292,
0x2294, 0xB06C,
0x2296, 0x4130,
0x2298, 0x0022,
0x229A, 0x1133,
0x229C, 0x4466,
0x229E, 0x5577,
0x2E00, 0x425F,
0x2E02, 0x0250,
0x2E04, 0xF37F,
0x2E06, 0x421E,
0x2E08, 0x0254,
0x2E0A, 0x903F,
0x2E0C, 0x0003,
0x2E0E, 0x2405,
0x2E10, 0xC3D2,
0x2E12, 0x0255,
0x2E14, 0x0900,
0x2E16, 0x732C,
0x2E18, 0x4130,
0x2E1A, 0x120E,
0x2E1C, 0x403D,
0x2E1E, 0xFE32,
0x2E20, 0x120D,
0x2E22, 0x120B,
0x2E24, 0x120A,
0x2E26, 0x1209,
0x2E28, 0x421B,
0x2E2A, 0x0256,
0x2E2C, 0x4F0C,
0x2E2E, 0x4030,
0x2E30, 0xD72A,
0x2E32, 0x413E,
0x2E34, 0xD03E,
0x2E36, 0x0009,
0x2E38, 0x4E82,
0x2E3A, 0x0254,
0x2E3C, 0x4130,
0x2FFE, 0xB000,
0x33DE, 0x84D0,
0x33E0, 0x0000,
0x33E2, 0x0000,
0x33E4, 0x0000,
0x33E6, 0x0000,
0x33E8, 0x0000,
0x33EA, 0x0000,
0x33EC, 0x0000,
0x34A8, 0x0042,
0x34AA, 0x0000,
0x34AC, 0x0000,
0x34AE, 0x0000,
0x34B0, 0x0000,
0x34B2, 0x0064,
0x34B4, 0x0000,
0x34B6, 0x0000,
0x34B8, 0x0000,
0x34BA, 0x0000,
0x34BC, 0x00C8,
0x34BE, 0x0000,
0x34C0, 0x0000,
0x34C2, 0x0000,
0x34C4, 0x0000,
0x34C6, 0x012C,
0x34C8, 0x0000,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x0000,
0x34D0, 0x0040,
0x34D2, 0x0040,
0x34D4, 0x003F,
0x34D6, 0x003F,
0x34D8, 0x003E,
0x34DA, 0x003D,
0x34DC, 0x003C,
0x34DE, 0x003C,
0x34E0, 0x003C,
0x34E2, 0x003C,
0x34E4, 0x003D,
0x34E6, 0x003E,
0x34E8, 0x003F,
0x34EA, 0x0040,
0x34EC, 0x0040,
0x34EE, 0x0042,
0x34F0, 0x0044,
0x34F2, 0x0046,
0x34F4, 0x0048,
0x34F6, 0x004A,
0x34F8, 0x004C,
0x34FA, 0x004E,
0x34FC, 0x0050,
0x34FE, 0x0054,
0x3500, 0x0058,
0x3502, 0x005C,
0x3504, 0x0062,
0x3506, 0x0068,
0x3508, 0x006E,
0x350A, 0x0074,
0x350C, 0x007A,
0x350E, 0x0080,
0x3510, 0x0040,
0x3512, 0x0040,
0x3514, 0x0042,
0x3516, 0x0045,
0x3518, 0x0049,
0x351A, 0x004E,
0x351C, 0x0053,
0x351E, 0x0058,
0x3520, 0x005D,
0x3522, 0x0062,
0x3524, 0x0067,
0x3526, 0x006C,
0x3528, 0x0071,
0x352A, 0x0076,
0x352C, 0x0078,
0x352E, 0x0080,
0x3530, 0x0085,
0x3532, 0x008A,
0x3534, 0x008F,
0x3536, 0x0094,
0x3538, 0x0099,
0x353A, 0x009E,
0x353C, 0x00A3,
0x353E, 0x00A8,
0x3540, 0x00AD,
0x3542, 0x00B2,
0x3544, 0x00B7,
0x3546, 0x00BC,
0x3548, 0x00C1,
0x354A, 0x00C6,
0x354C, 0x00C8,
0x354E, 0x00D0,
0xBFFE, 0x8000,
0x0510, 0x007F,
0x0512, 0x007F,
0x0514, 0x007F,
0x0516, 0x007F,
0x0260, 0x0021,
0x0266, 0x000B,
0x026A, 0x0064,
0x0256, 0x0100,
0x0258, 0x0002,
0x025A, 0x03E8,
0x025C, 0x0002,
0x0250, 0x0000,
0x0254, 0x0010,
0x0354, 0x1A00,
0x0410, 0x2000,
0x043A, 0x0031,
0x0560, 0x90F0,
0x0900, 0x0002,
0x0910, 0x0002,
0x0912, 0x0102,
0x170A, 0x0041,
0x1714, 0x004A,
0x1716, 0xB6E7,
0x1718, 0x0001,
0x17B0, 0x0050,
0x17B2, 0x029D,
0x17B4, 0x0001,
0x17B8, 0x0002,
0x171A, 0x017C,
0x171C, 0x00EE,
0x1720, 0x0041,
0x0A04, 0xB400,
0x0A06, 0xD400,
0x0A08, 0xC88C,
0x0A0A, 0xC381,
0x0A0C, 0xF750,
0x0A0E, 0xFCD8,
0x0A10, 0xC040,
0x0A12, 0x1700,
0x0A20, 0x0015,
0x0600, 0x11B1,
0x0602, 0x0152,
0x0606, 0x01EB,
0x06B4, 0x3FF0,
0x06E2, 0xCCCC,
0x0618, 0x0A80,
0x0666, 0xB050,
0x0674, 0x03FF,
0x0B10, 0x403E,
0x0D00, 0x400B,
0x0E1E, 0x0001,
0x0736, 0x500B,
0x0738, 0xF030,
0x0730, 0xB74B,
0x0708, 0x2F80,
0x070C, 0x01FF,
0x0740, 0x008F,
0x0750, 0x0100,
0x1002, 0xC319,
0x1048, 0x0000,
0x1044, 0x0000,
0x1046, 0x0004,
0x105A, 0x0001,
0x105C, 0x0F00,
0x1060, 0x3408,
0x027E, 0x0100,
};

static kal_uint16 hi1631q_capture_setting[] = {
/* capture 4640x3488 30fps (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x001A,
0x34AC, 0x001C,
0x34AE, 0x001C,
0x34B0, 0x001A,
0x34B2, 0x0050,
0x34B4, 0x0023,
0x34B6, 0x001B,
0x34B8, 0x001B,
0x34BA, 0x0023,
0x34BC, 0x0050,
0x34BE, 0x0025,
0x34C0, 0x000E,
0x34C2, 0x000E,
0x34C4, 0x0025,
0x34C6, 0x1024,
0x34C8, 0x0026,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x002A,
0x34D0, 0x0040,
0x34D2, 0x0040,
0x34D4, 0x003F,
0x34D6, 0x003F,
0x34D8, 0x003E,
0x34DA, 0x003D,
0x34DC, 0x003C,
0x34DE, 0x003C,
0x34E0, 0x003C,
0x34E2, 0x003C,
0x34E4, 0x003D,
0x34E6, 0x003E,
0x34E8, 0x003F,
0x34EA, 0x0040,
0x34EC, 0x0040,
0x34EE, 0x0042,
0x34F0, 0x0044,
0x34F2, 0x0046,
0x34F4, 0x0048,
0x34F6, 0x004A,
0x34F8, 0x004C,
0x34FA, 0x004E,
0x34FC, 0x0050,
0x34FE, 0x0054,
0x3500, 0x0058,
0x3502, 0x005C,
0x3504, 0x0062,
0x3506, 0x0068,
0x3508, 0x006E,
0x350A, 0x0074,
0x350C, 0x007A,
0x350E, 0x0080,
0x0206, 0x02C8,
0x0204, 0x0008,
0x020A, 0x0E9D,
0x020E, 0x0EA1,
0x0212, 0x0000,
0x022A, 0x0017,
0x022C, 0x0E21,
0x0224, 0x0050,
0x022E, 0x0DEF,
0x0234, 0x1111,
0x0238, 0x1111,
0x023A, 0x2121,
0x0268, 0x00FF,
0x0440, 0x001D,
0x1710, 0x0EE3,
0x1712, 0x009A,
0x17B6, 0x0000,
0x06CC, 0x0000,
0x0B04, 0x0014,
0x0B12, 0x1220,
0x0B14, 0x0DA0,
0x0B20, 0x0100,
0x0F00, 0x0000,
0x0F06, 0x0000,
0x0F04, 0x0020,
0x0F08, 0x0022,
0x0F0A, 0x1133,
0x0F0C, 0x4466,
0x0F0E, 0x5577,
0x0732, 0xB8B0,
0x103E, 0x0000,
0x1010, 0x02E4,
0x1012, 0x001D,
0x1014, 0x0001,
0x1016, 0x0001,
0x1020, 0xC107,
0x1022, 0x071B,
0x1024, 0x0406,
0x1026, 0x0908,
0x1028, 0x1207,
0x102A, 0x0A0D,
0x102C, 0x0A0A,
};


static kal_uint16 hi1631q_preview_setting[] = {
/* preview 2320x1744 30fps (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x0121,
0x34AC, 0x0121,
0x34AE, 0x0121,
0x34B0, 0x0121,
0x34B2, 0x004A,
0x34B4, 0x011D,
0x34B6, 0x011D,
0x34B8, 0x011D,
0x34BA, 0x011D,
0x34BC, 0x0050,
0x34BE, 0x0109,
0x34C0, 0x010F,
0x34C2, 0x010F,
0x34C4, 0x0109,
0x34C6, 0x1024,
0x34C8, 0x000A,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x000A,
0x34D0, 0x0040,
0x34D2, 0x003E,
0x34D4, 0x003C,
0x34D6, 0x003A,
0x34D8, 0x0038,
0x34DA, 0x0034,
0x34DC, 0x0030,
0x34DE, 0x002E,
0x34E0, 0x002D,
0x34E2, 0x002C,
0x34E4, 0x002A,
0x34E6, 0x0028,
0x34E8, 0x0026,
0x34EA, 0x0024,
0x34EC, 0x0022,
0x34EE, 0x0020,
0x34F0, 0x001E,
0x34F2, 0x001E,
0x34F4, 0x001E,
0x34F6, 0x001E,
0x34F8, 0x001E,
0x34FA, 0x001E,
0x34FC, 0x001E,
0x34FE, 0x001E,
0x3500, 0x001E,
0x3502, 0x001E,
0x3504, 0x001E,
0x3506, 0x0022,
0x3508, 0x0026,
0x350A, 0x002A,
0x350C, 0x002E,
0x350E, 0x0032,
0x0206, 0x02C8,
0x0204, 0x0009,
0x020A, 0x0E9D,
0x020E, 0x0EA1,
0x0212, 0x0000,
0x022A, 0x0016,
0x022C, 0x0E23,
0x0224, 0x004C,
0x022E, 0x0DF2,
0x0234, 0x2222,
0x0238, 0x2222,
0x023A, 0x4242,
0x0268, 0x00FF,
0x0440, 0x001D,
0x1710, 0x0811,
0x1712, 0x0098,
0x17B6, 0x0040,
0x06CC, 0x00FF,
0x0B04, 0x0034,
0x0B12, 0x0910,
0x0B14, 0x06D0,
0x0B20, 0x5200,
0x0F00, 0x0400,
0x0F06, 0x0002,
0x0F04, 0x0010,
0x0F08, 0x0011,
0x0F0A, 0x2233,
0x0F0C, 0x4455,
0x0F0E, 0x6677,
0x0732, 0xB9B0,
0x103E, 0x0100,
0x1010, 0x00A5,
0x1012, 0x0004,
0x1014, 0x0001,
0x1016, 0x0001,
0x1020, 0xC103,
0x1022, 0x040D,
0x1024, 0x0304,
0x1026, 0x0505,
0x1028, 0x0B04,
0x102A, 0x0507,
0x102C, 0x0A0A,
};


static kal_uint16 hi1631q_normal_video_setting[] = {
/* video 2320x1744 30fps (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x0121,
0x34AC, 0x0121,
0x34AE, 0x0121,
0x34B0, 0x0121,
0x34B2, 0x004A,
0x34B4, 0x011D,
0x34B6, 0x011D,
0x34B8, 0x011D,
0x34BA, 0x011D,
0x34BC, 0x0050,
0x34BE, 0x0109,
0x34C0, 0x010F,
0x34C2, 0x010F,
0x34C4, 0x0109,
0x34C6, 0x1024,
0x34C8, 0x000A,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x000A,
0x34D0, 0x0040,
0x34D2, 0x003E,
0x34D4, 0x003C,
0x34D6, 0x003A,
0x34D8, 0x0038,
0x34DA, 0x0034,
0x34DC, 0x0030,
0x34DE, 0x002E,
0x34E0, 0x002D,
0x34E2, 0x002C,
0x34E4, 0x002A,
0x34E6, 0x0028,
0x34E8, 0x0026,
0x34EA, 0x0024,
0x34EC, 0x0022,
0x34EE, 0x0020,
0x34F0, 0x001E,
0x34F2, 0x001E,
0x34F4, 0x001E,
0x34F6, 0x001E,
0x34F8, 0x001E,
0x34FA, 0x001E,
0x34FC, 0x001E,
0x34FE, 0x001E,
0x3500, 0x001E,
0x3502, 0x001E,
0x3504, 0x001E,
0x3506, 0x0022,
0x3508, 0x0026,
0x350A, 0x002A,
0x350C, 0x002E,
0x350E, 0x0032,
0x0206, 0x02C8,
0x0204, 0x0009,
0x020A, 0x0E9D,
0x020E, 0x0EA1,
0x0212, 0x0000,
0x022A, 0x0016,
0x022C, 0x0E23,
0x0224, 0x004C,
0x022E, 0x0DF2,
0x0234, 0x2222,
0x0238, 0x2222,
0x023A, 0x4242,
0x0268, 0x00FF,
0x0440, 0x001D,
0x1710, 0x0811,
0x1712, 0x0098,
0x17B6, 0x0040,
0x06CC, 0x00FF,
0x0B04, 0x0034,
0x0B12, 0x0910,
0x0B14, 0x06D0,
0x0B20, 0x5200,
0x0F00, 0x0400,
0x0F06, 0x0002,
0x0F04, 0x0010,
0x0F08, 0x0011,
0x0F0A, 0x2233,
0x0F0C, 0x4455,
0x0F0E, 0x6677,
0x0732, 0xB9B0,
0x103E, 0x0100,
0x1010, 0x00A5,
0x1012, 0x0004,
0x1014, 0x0001,
0x1016, 0x0001,
0x1020, 0xC103,
0x1022, 0x040D,
0x1024, 0x0304,
0x1026, 0x0505,
0x1028, 0x0B04,
0x102A, 0x0507,
0x102C, 0x0A0A,
};

static kal_uint16 hi1631q_hs_video_setting[] = {
/* hs video 1280x720 120fps (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x0121,
0x34AC, 0x0121,
0x34AE, 0x0121,
0x34B0, 0x0121,
0x34B2, 0x004A,
0x34B4, 0x011D,
0x34B6, 0x011D,
0x34B8, 0x011D,
0x34BA, 0x011D,
0x34BC, 0x0050,
0x34BE, 0x0109,
0x34C0, 0x010F,
0x34C2, 0x010F,
0x34C4, 0x0109,
0x34C6, 0x1024,
0x34C8, 0x000A,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x000A,
0x34D0, 0x0040,
0x34D2, 0x003E,
0x34D4, 0x003C,
0x34D6, 0x003A,
0x34D8, 0x0038,
0x34DA, 0x0034,
0x34DC, 0x0030,
0x34DE, 0x002E,
0x34E0, 0x002D,
0x34E2, 0x002C,
0x34E4, 0x002A,
0x34E6, 0x0028,
0x34E8, 0x0026,
0x34EA, 0x0024,
0x34EC, 0x0022,
0x34EE, 0x0020,
0x34F0, 0x001E,
0x34F2, 0x001E,
0x34F4, 0x001E,
0x34F6, 0x001E,
0x34F8, 0x001E,
0x34FA, 0x001E,
0x34FC, 0x001E,
0x34FE, 0x001E,
0x3500, 0x001E,
0x3502, 0x001E,
0x3504, 0x001E,
0x3506, 0x0022,
0x3508, 0x0026,
0x350A, 0x002A,
0x350C, 0x002E,
0x350E, 0x0032,
0x0206, 0x02C8,
0x0204, 0x0009,
0x020A, 0x03A4,
0x020E, 0x03A8,
0x0212, 0x0000,
0x022A, 0x0016,
0x022C, 0x0E23,
0x0224, 0x044C,
0x022E, 0x09F2,
0x0234, 0x2222,
0x0238, 0x2222,
0x023A, 0x4242,
0x0268, 0x00FF,
0x0440, 0x001D,
0x1710, 0x0411,
0x1712, 0x0096,
0x17B6, 0x0040,
0x06CC, 0x00FF,
0x0B04, 0x0034,
0x0B12, 0x0500,
0x0B14, 0x02D0,
0x0B20, 0x5200,
0x0F00, 0x0400,
0x0F06, 0x0002,
0x0F04, 0x0218,
0x0F08, 0x0011,
0x0F0A, 0x2233,
0x0F0C, 0x4455,
0x0F0E, 0x6677,
0x0732, 0xB9B0,
0x103E, 0x0100,
0x1010, 0x00A5,
0x1012, 0x00A7,
0x1014, 0x0042,
0x1016, 0x0042,
0x1020, 0xC103,
0x1022, 0x040D,
0x1024, 0x0304,
0x1026, 0x0505,
0x1028, 0x0B04,
0x102A, 0x0507,
0x102C, 0x0A0A,
};

static kal_uint16 hi1631q_slim_video_setting[] = {
/* slim video 1280x720 120fps (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x0121,
0x34AC, 0x0121,
0x34AE, 0x0121,
0x34B0, 0x0121,
0x34B2, 0x004A,
0x34B4, 0x011D,
0x34B6, 0x011D,
0x34B8, 0x011D,
0x34BA, 0x011D,
0x34BC, 0x0050,
0x34BE, 0x0109,
0x34C0, 0x010F,
0x34C2, 0x010F,
0x34C4, 0x0109,
0x34C6, 0x1024,
0x34C8, 0x000A,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x000A,
0x34D0, 0x0040,
0x34D2, 0x003E,
0x34D4, 0x003C,
0x34D6, 0x003A,
0x34D8, 0x0038,
0x34DA, 0x0034,
0x34DC, 0x0030,
0x34DE, 0x002E,
0x34E0, 0x002D,
0x34E2, 0x002C,
0x34E4, 0x002A,
0x34E6, 0x0028,
0x34E8, 0x0026,
0x34EA, 0x0024,
0x34EC, 0x0022,
0x34EE, 0x0020,
0x34F0, 0x001E,
0x34F2, 0x001E,
0x34F4, 0x001E,
0x34F6, 0x001E,
0x34F8, 0x001E,
0x34FA, 0x001E,
0x34FC, 0x001E,
0x34FE, 0x001E,
0x3500, 0x001E,
0x3502, 0x001E,
0x3504, 0x001E,
0x3506, 0x0022,
0x3508, 0x0026,
0x350A, 0x002A,
0x350C, 0x002E,
0x350E, 0x0032,
0x0206, 0x02C8,
0x0204, 0x0009,
0x020A, 0x03A4,
0x020E, 0x03A8,
0x0212, 0x0000,
0x022A, 0x0016,
0x022C, 0x0E23,
0x0224, 0x044C,
0x022E, 0x09F2,
0x0234, 0x2222,
0x0238, 0x2222,
0x023A, 0x4242,
0x0268, 0x00FF,
0x0440, 0x001D,
0x1710, 0x0411,
0x1712, 0x0096,
0x17B6, 0x0040,
0x06CC, 0x00FF,
0x0B04, 0x0034,
0x0B12, 0x0500,
0x0B14, 0x02D0,
0x0B20, 0x5200,
0x0F00, 0x0400,
0x0F06, 0x0002,
0x0F04, 0x0218,
0x0F08, 0x0011,
0x0F0A, 0x2233,
0x0F0C, 0x4455,
0x0F0E, 0x6677,
0x0732, 0xB9B0,
0x103E, 0x0100,
0x1010, 0x00A5,
0x1012, 0x00A7,
0x1014, 0x0042,
0x1016, 0x0042,
0x1020, 0xC103,
0x1022, 0x040D,
0x1024, 0x0304,
0x1026, 0x0505,
0x1028, 0x0B04,
0x102A, 0x0507,
0x102C, 0x0A0A,
};

static kal_uint16 hi1631q_custom1_setting[] = {
/* capture 15fps (cap1) (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x001A,
0x34AC, 0x001C,
0x34AE, 0x001C,
0x34B0, 0x001A,
0x34B2, 0x0050,
0x34B4, 0x0023,
0x34B6, 0x001B,
0x34B8, 0x001B,
0x34BA, 0x0023,
0x34BC, 0x0050,
0x34BE, 0x0025,
0x34C0, 0x000E,
0x34C2, 0x000E,
0x34C4, 0x0025,
0x34C6, 0x1024,
0x34C8, 0x0026,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x002A,
0x34D0, 0x0040,
0x34D2, 0x0040,
0x34D4, 0x003F,
0x34D6, 0x003F,
0x34D8, 0x003E,
0x34DA, 0x003D,
0x34DC, 0x003C,
0x34DE, 0x003C,
0x34E0, 0x003C,
0x34E2, 0x003C,
0x34E4, 0x003D,
0x34E6, 0x003E,
0x34E8, 0x003F,
0x34EA, 0x0040,
0x34EC, 0x0040,
0x34EE, 0x0042,
0x34F0, 0x0044,
0x34F2, 0x0046,
0x34F4, 0x0048,
0x34F6, 0x004A,
0x34F8, 0x004C,
0x34FA, 0x004E,
0x34FC, 0x0050,
0x34FE, 0x0054,
0x3500, 0x0058,
0x3502, 0x005C,
0x3504, 0x0062,
0x3506, 0x0068,
0x3508, 0x006E,
0x350A, 0x0074,
0x350C, 0x007A,
0x350E, 0x0080,
0x0206, 0x0516,
0x0204, 0x0008,
0x020A, 0x0FAB,
0x020E, 0x1000,
0x0212, 0x0000,
0x022A, 0x0017,
0x022C, 0x0E17,
0x0224, 0x004C,
0x022E, 0x0DF3,
0x0234, 0x1111,
0x0238, 0x1111,
0x023A, 0x2121,
0x0260, 0x0021,
0x0268, 0x008C,
0x026A, 0x0064,
0x0410, 0x2000,
0x0440, 0x0010,
0x1710, 0x0E68,
0x1712, 0x0122,
0x1716, 0xF003,
0x1718, 0x0000,
0x17B6, 0x0000,
0x06E2, 0xCCCC,
0x06CC, 0x0000,
0x0B04, 0x0016,
0x0B12, 0x1230,
0x0B14, 0x0DA8,
0x0B20, 0x0100,
0x0F00, 0x0000,
0x0F06, 0x0000,
0x0F04, 0x0018,
0x0F08, 0x0022,
0x0F0A, 0x1133,
0x0F0C, 0x4466,
0x0F0E, 0x5577,
0x0D00, 0x400B,
0x0D2A, 0x125F,
0x1102, 0x0408,
0x1108, 0x2006,
0x1136, 0x2006,
0x1116, 0x0000,
0x1118, 0x0000,
0x1200, 0x09FF,
0x1204, 0x0000,
0x120A, 0x0050,
0x1212, 0x2850,
0x121E, 0x2150,
0x1220, 0x0078,
0x1222, 0x003C,
0x1224, 0x0104,
0x1226, 0x1EA0,
0x0730, 0xC88B,
0x0732, 0xB9B0,
0x103E, 0x0000,
0x1010, 0x0309,
0x1012, 0x0037,
0x1014, 0x000B,
0x1016, 0x000B,
0x1020, 0xC103,
0x1022, 0x030E,
0x1024, 0x0204,
0x1026, 0x0205,
0x1028, 0x0904,
0x102A, 0x0505,
0x102C, 0x0A0F,
};

static kal_uint16 hi1631q_custom2_setting[] = {
/* unused: same as custom1 (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x001A,
0x34AC, 0x001C,
0x34AE, 0x001C,
0x34B0, 0x001A,
0x34B2, 0x0050,
0x34B4, 0x0023,
0x34B6, 0x001B,
0x34B8, 0x001B,
0x34BA, 0x0023,
0x34BC, 0x0050,
0x34BE, 0x0025,
0x34C0, 0x000E,
0x34C2, 0x000E,
0x34C4, 0x0025,
0x34C6, 0x1024,
0x34C8, 0x0026,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x002A,
0x34D0, 0x0040,
0x34D2, 0x0040,
0x34D4, 0x003F,
0x34D6, 0x003F,
0x34D8, 0x003E,
0x34DA, 0x003D,
0x34DC, 0x003C,
0x34DE, 0x003C,
0x34E0, 0x003C,
0x34E2, 0x003C,
0x34E4, 0x003D,
0x34E6, 0x003E,
0x34E8, 0x003F,
0x34EA, 0x0040,
0x34EC, 0x0040,
0x34EE, 0x0042,
0x34F0, 0x0044,
0x34F2, 0x0046,
0x34F4, 0x0048,
0x34F6, 0x004A,
0x34F8, 0x004C,
0x34FA, 0x004E,
0x34FC, 0x0050,
0x34FE, 0x0054,
0x3500, 0x0058,
0x3502, 0x005C,
0x3504, 0x0062,
0x3506, 0x0068,
0x3508, 0x006E,
0x350A, 0x0074,
0x350C, 0x007A,
0x350E, 0x0080,
0x0206, 0x0516,
0x0204, 0x0008,
0x020A, 0x0FAB,
0x020E, 0x1000,
0x0212, 0x0000,
0x022A, 0x0017,
0x022C, 0x0E17,
0x0224, 0x004C,
0x022E, 0x0DF3,
0x0234, 0x1111,
0x0238, 0x1111,
0x023A, 0x2121,
0x0260, 0x0021,
0x0268, 0x008C,
0x026A, 0x0064,
0x0410, 0x2000,
0x0440, 0x0010,
0x1710, 0x0E68,
0x1712, 0x0122,
0x1716, 0xF003,
0x1718, 0x0000,
0x17B6, 0x0000,
0x06E2, 0xCCCC,
0x06CC, 0x0000,
0x0B04, 0x0016,
0x0B12, 0x1230,
0x0B14, 0x0DA8,
0x0B20, 0x0100,
0x0F00, 0x0000,
0x0F06, 0x0000,
0x0F04, 0x0018,
0x0F08, 0x0022,
0x0F0A, 0x1133,
0x0F0C, 0x4466,
0x0F0E, 0x5577,
0x0D00, 0x400B,
0x0D2A, 0x125F,
0x1102, 0x0408,
0x1108, 0x2006,
0x1136, 0x2006,
0x1116, 0x0000,
0x1118, 0x0000,
0x1200, 0x09FF,
0x1204, 0x0000,
0x120A, 0x0050,
0x1212, 0x2850,
0x121E, 0x2150,
0x1220, 0x0078,
0x1222, 0x003C,
0x1224, 0x0104,
0x1226, 0x1EA0,
0x0730, 0xC88B,
0x0732, 0xB9B0,
0x103E, 0x0000,
0x1010, 0x0309,
0x1012, 0x0037,
0x1014, 0x000B,
0x1016, 0x000B,
0x1020, 0xC103,
0x1022, 0x030E,
0x1024, 0x0204,
0x1026, 0x0205,
0x1028, 0x0904,
0x102A, 0x0505,
0x102C, 0x0A0F,
};


static kal_uint16 hi1631q_custom3_setting[] = {
/* unused: same as custom1 (stock Image) */
0x34A8, 0x0041,
0x34AA, 0x001A,
0x34AC, 0x001C,
0x34AE, 0x001C,
0x34B0, 0x001A,
0x34B2, 0x0050,
0x34B4, 0x0023,
0x34B6, 0x001B,
0x34B8, 0x001B,
0x34BA, 0x0023,
0x34BC, 0x0050,
0x34BE, 0x0025,
0x34C0, 0x000E,
0x34C2, 0x000E,
0x34C4, 0x0025,
0x34C6, 0x1024,
0x34C8, 0x0026,
0x34CA, 0x0000,
0x34CC, 0x0000,
0x34CE, 0x002A,
0x34D0, 0x0040,
0x34D2, 0x0040,
0x34D4, 0x003F,
0x34D6, 0x003F,
0x34D8, 0x003E,
0x34DA, 0x003D,
0x34DC, 0x003C,
0x34DE, 0x003C,
0x34E0, 0x003C,
0x34E2, 0x003C,
0x34E4, 0x003D,
0x34E6, 0x003E,
0x34E8, 0x003F,
0x34EA, 0x0040,
0x34EC, 0x0040,
0x34EE, 0x0042,
0x34F0, 0x0044,
0x34F2, 0x0046,
0x34F4, 0x0048,
0x34F6, 0x004A,
0x34F8, 0x004C,
0x34FA, 0x004E,
0x34FC, 0x0050,
0x34FE, 0x0054,
0x3500, 0x0058,
0x3502, 0x005C,
0x3504, 0x0062,
0x3506, 0x0068,
0x3508, 0x006E,
0x350A, 0x0074,
0x350C, 0x007A,
0x350E, 0x0080,
0x0206, 0x0516,
0x0204, 0x0008,
0x020A, 0x0FAB,
0x020E, 0x1000,
0x0212, 0x0000,
0x022A, 0x0017,
0x022C, 0x0E17,
0x0224, 0x004C,
0x022E, 0x0DF3,
0x0234, 0x1111,
0x0238, 0x1111,
0x023A, 0x2121,
0x0260, 0x0021,
0x0268, 0x008C,
0x026A, 0x0064,
0x0410, 0x2000,
0x0440, 0x0010,
0x1710, 0x0E68,
0x1712, 0x0122,
0x1716, 0xF003,
0x1718, 0x0000,
0x17B6, 0x0000,
0x06E2, 0xCCCC,
0x06CC, 0x0000,
0x0B04, 0x0016,
0x0B12, 0x1230,
0x0B14, 0x0DA8,
0x0B20, 0x0100,
0x0F00, 0x0000,
0x0F06, 0x0000,
0x0F04, 0x0018,
0x0F08, 0x0022,
0x0F0A, 0x1133,
0x0F0C, 0x4466,
0x0F0E, 0x5577,
0x0D00, 0x400B,
0x0D2A, 0x125F,
0x1102, 0x0408,
0x1108, 0x2006,
0x1136, 0x2006,
0x1116, 0x0000,
0x1118, 0x0000,
0x1200, 0x09FF,
0x1204, 0x0000,
0x120A, 0x0050,
0x1212, 0x2850,
0x121E, 0x2150,
0x1220, 0x0078,
0x1222, 0x003C,
0x1224, 0x0104,
0x1226, 0x1EA0,
0x0730, 0xC88B,
0x0732, 0xB9B0,
0x103E, 0x0000,
0x1010, 0x0309,
0x1012, 0x0037,
0x1014, 0x000B,
0x1016, 0x000B,
0x1020, 0xC103,
0x1022, 0x030E,
0x1024, 0x0204,
0x1026, 0x0205,
0x1028, 0x0904,
0x102A, 0x0505,
0x102C, 0x0A0F,
};




static void sensor_init(void)
{
	pr_debug("Hi-1631Q init start\n");
	hi1631q_table_write_cmos_sensor(hi1631q_init_setting,
		sizeof(hi1631q_init_setting)/sizeof(kal_uint16));
	pr_debug("Hi-1631Q init end\n");

}	/*	  sensor_init  */

static void preview_setting(void)
{
	pr_debug("Hi-1631Q preview_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_preview_setting,
		sizeof(hi1631q_preview_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q preview_setting end\n");

} /* preview_setting */


/*4M size 30fps*/
static void capture_setting(void)
{
	pr_debug("Hi-1631Q capture_setting start\n");
	/*************MIPI output setting************/
	hi1631q_table_write_cmos_sensor(hi1631q_capture_setting,
		sizeof(hi1631q_capture_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q capture_setting end\n");
}

static void normal_video_setting(kal_uint16 currefps)
{
	pr_debug("Hi-1631Q normal_video_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_normal_video_setting,
		sizeof(hi1631q_normal_video_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q normal_video_setting end\n");
}

static void hs_video_setting(void)
{
	pr_debug("Hi-1631Q hs_video_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_hs_video_setting,
		sizeof(hi1631q_hs_video_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q hs_video_setting end\n");
}

static void slim_video_setting(void)
{
	pr_debug("Hi-1631Q slim_video_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_slim_video_setting,
		sizeof(hi1631q_slim_video_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q slim_video_setting end\n");
}

/*full size 30fps*/
static void custom1_setting(void)
{
	pr_debug("Hi-1631Q custom1_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_custom1_setting,
		sizeof(hi1631q_custom1_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q custom1_setting end\n");
}

/*full size 30fps*/
static void custom2_setting(void)
{
	pr_debug("Hi-1631Q custom2_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_custom2_setting,
		sizeof(hi1631q_custom2_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q custom2_setting end\n");
}


/*full size 30fps*/
static void custom3_setting(void)
{
	pr_debug("Hi-1631Q custom3_setting start\n");

	hi1631q_table_write_cmos_sensor(hi1631q_custom3_setting,
		sizeof(hi1631q_custom3_setting)/sizeof(kal_uint16));

	pr_debug("Hi-1631Q custom3_setting end\n");
}

/*************************************************************************
 * FUNCTION
 *	get_imgsensor_id
 *
 * DESCRIPTION
 *	This function get the sensor ID
 *
 * PARAMETERS
 *	*sensorID : return the sensor ID
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint32 get_imgsensor_id(UINT32 *sensor_id)
{
	kal_uint8 i = 0;
	kal_uint8 retry = 2;
	/*sensor have two i2c address 0x34 & 0x20,
	 *we should detect the module used i2c address
	 */
	while (imgsensor_info.i2c_addr_table[i] != 0xff) {
		spin_lock(&imgsensor_drv_lock);
		imgsensor.i2c_write_id = imgsensor_info.i2c_addr_table[i];
		spin_unlock(&imgsensor_drv_lock);
		do {
			*sensor_id = return_sensor_id();
			if (*sensor_id == imgsensor_info.sensor_id) {
				imgsensor_info.module_id = 0x05;

				pr_debug("i2c write id: 0x%x, sensor id: 0x%x\n", imgsensor.i2c_write_id, *sensor_id);
				return ERROR_NONE;
			}

			pr_debug("Read sensor id fail,read:0x%x id: 0x%x\n", return_sensor_id(), imgsensor.i2c_write_id);
			retry--;
		} while (retry > 0);
		i++;
		retry = 2;
	}
	if (*sensor_id != imgsensor_info.sensor_id) {
		/*if Sensor ID is not correct,
		 *Must set *sensor_id to 0xFFFFFFFF
		 */
		*sensor_id = 0xFFFFFFFF;
		return ERROR_SENSOR_CONNECT_FAIL;
	}
	return ERROR_NONE;
}


/*************************************************************************
 * FUNCTION
 *	open
 *
 * DESCRIPTION
 *	This function initialize the registers of CMOS sensor
 *
 * PARAMETERS
 *	None
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint32 open(void)
{
	kal_uint8 i = 0;
	kal_uint8 retry = 2;
	kal_uint16 sensor_id = 0;

	printk("%s +\n", __func__);
	/*sensor have two i2c address 0x6c 0x6d & 0x21 0x20,
	 *we should detect the module used i2c address
	 */
	while (imgsensor_info.i2c_addr_table[i] != 0xff) {
		spin_lock(&imgsensor_drv_lock);
		imgsensor.i2c_write_id = imgsensor_info.i2c_addr_table[i];
		spin_unlock(&imgsensor_drv_lock);
		do {
			sensor_id = return_sensor_id();
			if (sensor_id == imgsensor_info.sensor_id) {
				printk("i2c write id: 0x%x, sensor id: 0x%x\n",
					imgsensor.i2c_write_id, sensor_id);
				break;
			}
			printk("Read sensor id fail, id: 0x%x\n",
				imgsensor.i2c_write_id);
			retry--;
		} while (retry > 0);
		i++;
		if (sensor_id == imgsensor_info.sensor_id)
			break;
		retry = 2;
	}
	if (imgsensor_info.sensor_id != sensor_id)
		return ERROR_SENSOR_CONNECT_FAIL;

	/* initail sequence write in  */

	sensor_init();

	spin_lock(&imgsensor_drv_lock);

	imgsensor.min_frame_length = imgsensor_info.pre.framelength;
	spin_unlock(&imgsensor_drv_lock);
	pr_debug("%s -\n", __func__);

	return ERROR_NONE;
} /* open */

/*************************************************************************
 * FUNCTION
 *	close
 *
 * DESCRIPTION
 *
 *
 * PARAMETERS
 *	None
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint32 close(void)
{
	pr_debug("E\n");
	/* No Need to implement this function */
	streaming_control(KAL_FALSE);
	return ERROR_NONE;
} /* close */


/*************************************************************************
 * FUNCTION
 * preview
 *
 * DESCRIPTION
 *	This function start the sensor preview.
 *
 * PARAMETERS
 *	*image_window : address pointer of pixel numbers in one period of HSYNC
 *  *sensor_config_data : address pointer of line numbers in one period of VSYNC
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint32 preview(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			  MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("%s E\n", __func__);

	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_PREVIEW;
	imgsensor.pclk = imgsensor_info.pre.pclk;
	imgsensor.line_length = imgsensor_info.pre.linelength;
	imgsensor.frame_length = imgsensor_info.pre.framelength;
	imgsensor.min_frame_length = imgsensor_info.pre.framelength;
	imgsensor.autoflicker_en = KAL_FALSE;
	spin_unlock(&imgsensor_drv_lock);

	preview_setting();


	return ERROR_NONE;
} /* preview */

/*************************************************************************
 * FUNCTION
 *	capture
 *
 * DESCRIPTION
 *	This function setup the CMOS sensor in capture MY_OUTPUT mode
 *
 * PARAMETERS
 *
 * RETURNS
 *	None
 *
 * GLOBALS AFFECTED
 *
 *************************************************************************/
static kal_uint32 capture(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			  MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");
	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_CAPTURE;

	if (imgsensor.current_fps == imgsensor_info.cap.max_framerate) {
		imgsensor.pclk = imgsensor_info.cap.pclk;
		imgsensor.line_length = imgsensor_info.cap.linelength;
		imgsensor.frame_length = imgsensor_info.cap.framelength;
		imgsensor.min_frame_length = imgsensor_info.cap.framelength;
	} else {
		imgsensor.pclk = imgsensor_info.custom1.pclk;
		imgsensor.line_length = imgsensor_info.custom1.linelength;
		imgsensor.frame_length = imgsensor_info.custom1.framelength;
		imgsensor.min_frame_length = imgsensor_info.custom1.framelength;
	}
	imgsensor.autoflicker_en = KAL_FALSE;

	spin_unlock(&imgsensor_drv_lock);

	if (imgsensor.current_fps == imgsensor_info.cap.max_framerate)
		capture_setting();
	else
		custom1_setting();

	return ERROR_NONE;
}	/* capture() */
static kal_uint32 normal_video(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
				MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");

	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_VIDEO;
	imgsensor.pclk = imgsensor_info.normal_video.pclk;
	imgsensor.line_length = imgsensor_info.normal_video.linelength;
	imgsensor.frame_length = imgsensor_info.normal_video.framelength;
	imgsensor.min_frame_length = imgsensor_info.normal_video.framelength;
	imgsensor.autoflicker_en = KAL_FALSE;
	spin_unlock(&imgsensor_drv_lock);

	normal_video_setting(imgsensor.current_fps);

	return ERROR_NONE;
}	/*	normal_video   */

static kal_uint32 hs_video(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
				MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");

	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_HIGH_SPEED_VIDEO;
	imgsensor.pclk = imgsensor_info.hs_video.pclk;
	/*imgsensor.video_mode = KAL_TRUE;*/
	imgsensor.line_length = imgsensor_info.hs_video.linelength;
	imgsensor.frame_length = imgsensor_info.hs_video.framelength;
	imgsensor.min_frame_length = imgsensor_info.hs_video.framelength;
	imgsensor.dummy_line = 0;
	imgsensor.dummy_pixel = 0;
	/*imgsensor.current_fps = 300;*/
	imgsensor.autoflicker_en = KAL_FALSE;
	spin_unlock(&imgsensor_drv_lock);

	hs_video_setting();

	return ERROR_NONE;
}	/*	hs_video   */

static kal_uint32 slim_video(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
				MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("%s. 720P@240FPS\n", __func__);

	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_SLIM_VIDEO;
	imgsensor.pclk = imgsensor_info.slim_video.pclk;
	/*imgsensor.video_mode = KAL_TRUE;*/
	imgsensor.line_length = imgsensor_info.slim_video.linelength;
	imgsensor.frame_length = imgsensor_info.slim_video.framelength;
	imgsensor.min_frame_length = imgsensor_info.slim_video.framelength;
	imgsensor.dummy_line = 0;
	imgsensor.dummy_pixel = 0;
	/*imgsensor.current_fps = 300;*/
	imgsensor.autoflicker_en = KAL_FALSE;
	spin_unlock(&imgsensor_drv_lock);

	slim_video_setting();

	return ERROR_NONE;
}	/* slim_video */

static kal_uint32 custom1(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			  MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");
	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_CUSTOM1;

	if (imgsensor.current_fps != imgsensor_info.custom1.max_framerate)
		pr_debug(
			"Warning: current_fps %d fps is not support, so use custom1's setting: %d fps!\n",
			imgsensor.current_fps,
			imgsensor_info.custom1.max_framerate / 10);
	imgsensor.pclk = imgsensor_info.custom1.pclk;
	imgsensor.line_length = imgsensor_info.custom1.linelength;
	imgsensor.frame_length = imgsensor_info.custom1.framelength;
	imgsensor.min_frame_length = imgsensor_info.custom1.framelength;
	imgsensor.autoflicker_en = KAL_FALSE;

	spin_unlock(&imgsensor_drv_lock);

	custom1_setting();

	return ERROR_NONE;
}	/* custom3() */

static kal_uint32 custom2(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			  MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");
	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_CUSTOM2;

	if (imgsensor.current_fps != imgsensor_info.custom2.max_framerate)
		pr_debug(
			"Warning: current_fps %d fps is not support, so use custom1's setting: %d fps!\n",
			imgsensor.current_fps,
			imgsensor_info.custom2.max_framerate / 10);
	imgsensor.pclk = imgsensor_info.custom2.pclk;
	imgsensor.line_length = imgsensor_info.custom2.linelength;
	imgsensor.frame_length = imgsensor_info.custom2.framelength;
	imgsensor.min_frame_length = imgsensor_info.custom2.framelength;
	imgsensor.autoflicker_en = KAL_FALSE;

	spin_unlock(&imgsensor_drv_lock);

	custom2_setting();

	return ERROR_NONE;
}	/* custom3() */


static kal_uint32 custom3(MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			  MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("E\n");
	spin_lock(&imgsensor_drv_lock);
	imgsensor.sensor_mode = IMGSENSOR_MODE_CUSTOM3;

	if (imgsensor.current_fps != imgsensor_info.custom3.max_framerate)
		pr_debug(
			"Warning: current_fps %d fps is not support, so use custom1's setting: %d fps!\n",
			imgsensor.current_fps,
			imgsensor_info.custom3.max_framerate / 10);
	imgsensor.pclk = imgsensor_info.custom3.pclk;
	imgsensor.line_length = imgsensor_info.custom3.linelength;
	imgsensor.frame_length = imgsensor_info.custom3.framelength;
	imgsensor.min_frame_length = imgsensor_info.custom3.framelength;
	imgsensor.autoflicker_en = KAL_FALSE;

	spin_unlock(&imgsensor_drv_lock);

	custom3_setting();

	return ERROR_NONE;
}	/* custom3() */


static kal_uint32
get_resolution(MSDK_SENSOR_RESOLUTION_INFO_STRUCT *sensor_resolution)
{
	pr_debug("E\n");
	sensor_resolution->SensorFullWidth =
		imgsensor_info.cap.grabwindow_width;
	sensor_resolution->SensorFullHeight =
		imgsensor_info.cap.grabwindow_height;

	sensor_resolution->SensorPreviewWidth =
		imgsensor_info.pre.grabwindow_width;
	sensor_resolution->SensorPreviewHeight =
		imgsensor_info.pre.grabwindow_height;

	sensor_resolution->SensorVideoWidth =
		imgsensor_info.normal_video.grabwindow_width;
	sensor_resolution->SensorVideoHeight =
		imgsensor_info.normal_video.grabwindow_height;

	sensor_resolution->SensorHighSpeedVideoWidth =
		imgsensor_info.hs_video.grabwindow_width;
	sensor_resolution->SensorHighSpeedVideoHeight =
		imgsensor_info.hs_video.grabwindow_height;

	sensor_resolution->SensorSlimVideoWidth =
		imgsensor_info.slim_video.grabwindow_width;
	sensor_resolution->SensorSlimVideoHeight =
		imgsensor_info.slim_video.grabwindow_height;

	sensor_resolution->SensorCustom1Width =
		imgsensor_info.custom1.grabwindow_width;
	sensor_resolution->SensorCustom1Height =
		imgsensor_info.custom1.grabwindow_height;

	sensor_resolution->SensorCustom2Width =
		imgsensor_info.custom2.grabwindow_width;
	sensor_resolution->SensorCustom2Height =
		imgsensor_info.custom2.grabwindow_height;

	sensor_resolution->SensorCustom3Width =
		imgsensor_info.custom3.grabwindow_width;
	sensor_resolution->SensorCustom3Height =
		imgsensor_info.custom3.grabwindow_height;

	sensor_resolution->SensorCustom4Width =
		imgsensor_info.custom4.grabwindow_width;
	sensor_resolution->SensorCustom4Height =
		imgsensor_info.custom4.grabwindow_height;

	return ERROR_NONE;
} /* get_resolution */

static kal_uint32 get_info(enum MSDK_SCENARIO_ID_ENUM scenario_id,
			   MSDK_SENSOR_INFO_STRUCT *sensor_info,
			   MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("scenario_id = %d\n", scenario_id);

	sensor_info->SensorClockPolarity = SENSOR_CLOCK_POLARITY_LOW;
	sensor_info->SensorClockFallingPolarity = SENSOR_CLOCK_POLARITY_LOW;
	sensor_info->SensorHsyncPolarity = SENSOR_CLOCK_POLARITY_LOW;
	sensor_info->SensorVsyncPolarity = SENSOR_CLOCK_POLARITY_LOW;
	sensor_info->SensorInterruptDelayLines = 4; /* not use */
	sensor_info->SensorResetActiveHigh = FALSE; /* not use */
	sensor_info->SensorResetDelayCount = 5; /* not use */

	sensor_info->SensroInterfaceType = imgsensor_info.sensor_interface_type;
	sensor_info->MIPIsensorType = imgsensor_info.mipi_sensor_type;
	sensor_info->SettleDelayMode = imgsensor_info.mipi_settle_delay_mode;
	sensor_info->SensorOutputDataFormat =
		imgsensor_info.sensor_output_dataformat;

	sensor_info->CaptureDelayFrame = imgsensor_info.cap_delay_frame;
	sensor_info->PreviewDelayFrame = imgsensor_info.pre_delay_frame;
	sensor_info->VideoDelayFrame = imgsensor_info.video_delay_frame;
	sensor_info->HighSpeedVideoDelayFrame =
		imgsensor_info.hs_video_delay_frame;
	sensor_info->SlimVideoDelayFrame =
		imgsensor_info.slim_video_delay_frame;
	sensor_info->Custom1DelayFrame = imgsensor_info.custom1_delay_frame;
	sensor_info->Custom2DelayFrame = imgsensor_info.custom2_delay_frame;
	sensor_info->Custom3DelayFrame = imgsensor_info.custom3_delay_frame;
	sensor_info->Custom4DelayFrame = imgsensor_info.custom4_delay_frame;

	sensor_info->SensorMasterClockSwitch = 0; /* not use */
	sensor_info->SensorDrivingCurrent = imgsensor_info.isp_driving_current;

	sensor_info->AEShutDelayFrame = imgsensor_info.ae_shut_delay_frame;
	sensor_info->AESensorGainDelayFrame =
		imgsensor_info.ae_sensor_gain_delay_frame;
	sensor_info->AEISPGainDelayFrame =
		imgsensor_info.ae_ispGain_delay_frame;
	sensor_info->IHDR_Support = imgsensor_info.ihdr_support;
	sensor_info->IHDR_LE_FirstLine = imgsensor_info.ihdr_le_firstline;
	sensor_info->SensorModeNum = imgsensor_info.sensor_mode_num;
	sensor_info->PDAF_Support = 0;
	sensor_info->SensorMIPILaneNumber = imgsensor_info.mipi_lane_num;
	sensor_info->TEMPERATURE_SUPPORT = imgsensor_info.temperature_support;
	sensor_info->SensorClockFreq = imgsensor_info.mclk;
	sensor_info->SensorClockDividCount = 3; /* not use */
	sensor_info->SensorClockRisingCount = 0;
	sensor_info->SensorClockFallingCount = 2; /* not use */
	sensor_info->SensorPixelClockCount = 3; /* not use */
	sensor_info->SensorDataLatchCount = 2; /* not use */

	sensor_info->MIPIDataLowPwr2HighSpeedTermDelayCount = 0;
	sensor_info->MIPICLKLowPwr2HighSpeedTermDelayCount = 0;
	sensor_info->SensorWidthSampling = 0; /* 0 is default 1x */
	sensor_info->SensorHightSampling = 0; /* 0 is default 1x */
	sensor_info->SensorPacketECCOrder = 1;

	sensor_info->FrameTimeDelayFrame =
		imgsensor_info.frame_time_delay_frame;

	switch (scenario_id) {
	case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		sensor_info->SensorGrabStartX = imgsensor_info.pre.startx;
		sensor_info->SensorGrabStartY = imgsensor_info.pre.starty;

		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.pre.mipi_data_lp2hs_settle_dc;

		break;
	case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
		sensor_info->SensorGrabStartX = imgsensor_info.cap.startx;
		sensor_info->SensorGrabStartY = imgsensor_info.cap.starty;

		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.cap.mipi_data_lp2hs_settle_dc;

		break;
	case MSDK_SCENARIO_ID_VIDEO_PREVIEW:

		sensor_info->SensorGrabStartX =
			imgsensor_info.normal_video.startx;
		sensor_info->SensorGrabStartY =
			imgsensor_info.normal_video.starty;

		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.normal_video.mipi_data_lp2hs_settle_dc;

		break;
	case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		sensor_info->SensorGrabStartX = imgsensor_info.hs_video.startx;
		sensor_info->SensorGrabStartY = imgsensor_info.hs_video.starty;

		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.hs_video.mipi_data_lp2hs_settle_dc;

		break;
	case MSDK_SCENARIO_ID_SLIM_VIDEO:
		sensor_info->SensorGrabStartX =
			imgsensor_info.slim_video.startx;
		sensor_info->SensorGrabStartY =
			imgsensor_info.slim_video.starty;
		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.slim_video.mipi_data_lp2hs_settle_dc;
		break;

	case MSDK_SCENARIO_ID_CUSTOM1:
		sensor_info->SensorGrabStartX =
			imgsensor_info.custom1.startx;
		sensor_info->SensorGrabStartY =
			imgsensor_info.custom1.starty;
		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.custom1.mipi_data_lp2hs_settle_dc;
		break;

	case MSDK_SCENARIO_ID_CUSTOM2:
		sensor_info->SensorGrabStartX =
			imgsensor_info.custom2.startx;
		sensor_info->SensorGrabStartY =
			imgsensor_info.custom2.starty;
		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.custom2.mipi_data_lp2hs_settle_dc;
		break;

	case MSDK_SCENARIO_ID_CUSTOM3:
		sensor_info->SensorGrabStartX =
			imgsensor_info.custom3.startx;
		sensor_info->SensorGrabStartY =
			imgsensor_info.custom3.starty;
		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.custom3.mipi_data_lp2hs_settle_dc;
		break;

	default:
		sensor_info->SensorGrabStartX = imgsensor_info.pre.startx;
		sensor_info->SensorGrabStartY = imgsensor_info.pre.starty;

		sensor_info->MIPIDataLowPwr2HighSpeedSettleDelayCount =
			imgsensor_info.pre.mipi_data_lp2hs_settle_dc;
		break;
	}

	return ERROR_NONE;
}	/*	get_info  */


static kal_uint32 control(enum MSDK_SCENARIO_ID_ENUM scenario_id,
			MSDK_SENSOR_EXPOSURE_WINDOW_STRUCT *image_window,
			MSDK_SENSOR_CONFIG_STRUCT *sensor_config_data)
{
	pr_debug("scenario_id = %d\n", scenario_id);
	spin_lock(&imgsensor_drv_lock);
	imgsensor.current_scenario_id = scenario_id;
	spin_unlock(&imgsensor_drv_lock);
	switch (scenario_id) {
	case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		preview(image_window, sensor_config_data);
		break;
	case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
		capture(image_window, sensor_config_data);
		break;
	case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
		normal_video(image_window, sensor_config_data);
		break;
	case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		hs_video(image_window, sensor_config_data);
		break;
	case MSDK_SCENARIO_ID_SLIM_VIDEO:
		slim_video(image_window, sensor_config_data);
		break;
	case MSDK_SCENARIO_ID_CUSTOM1:
	    custom1(image_window, sensor_config_data);
	break;
	case MSDK_SCENARIO_ID_CUSTOM2:
	    custom2(image_window, sensor_config_data);
	break;
	case MSDK_SCENARIO_ID_CUSTOM3:
	    custom3(image_window, sensor_config_data);
	break;

	default:
		pr_debug("Error ScenarioId setting");
		preview(image_window, sensor_config_data);
		return ERROR_INVALID_SCENARIO_ID;
	}

	return ERROR_NONE;
}	/* control() */



static kal_uint32 set_video_mode(UINT16 framerate)
{
	pr_debug("framerate = %d\n ", framerate);
	/* SetVideoMode Function should fix framerate */
	if (framerate == 0)
		/* Dynamic frame rate */
		return ERROR_NONE;
	spin_lock(&imgsensor_drv_lock);
	if ((framerate == 300) && (imgsensor.autoflicker_en == KAL_TRUE))
		imgsensor.current_fps = 296;
	else if ((framerate == 150) && (imgsensor.autoflicker_en == KAL_TRUE))
		imgsensor.current_fps = 146;
	else
		imgsensor.current_fps = framerate;
	spin_unlock(&imgsensor_drv_lock);
	set_max_framerate(imgsensor.current_fps, 1);

	return ERROR_NONE;
}

static kal_uint32 set_auto_flicker_mode(kal_bool enable, UINT16 framerate)
{
	spin_lock(&imgsensor_drv_lock);
	if (enable) /*enable auto flicker*/ {
		imgsensor.autoflicker_en = KAL_TRUE;
		pr_debug("enable! fps = %d", framerate);
	} else {
		 /*Cancel Auto flick*/
		imgsensor.autoflicker_en = KAL_FALSE;
	}
	spin_unlock(&imgsensor_drv_lock);

	return ERROR_NONE;
}


static kal_uint32 set_max_framerate_by_scenario(
		enum MSDK_SCENARIO_ID_ENUM scenario_id, MUINT32 framerate)
{
	kal_uint32 frame_length;

	pr_debug("scenario_id = %d, framerate = %d\n", scenario_id, framerate);

	switch (scenario_id) {
	case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		frame_length = imgsensor_info.pre.pclk / framerate * 10
				/ imgsensor_info.pre.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.pre.framelength)
		? (frame_length - imgsensor_info.pre.framelength) : 0;
		imgsensor.frame_length =
			imgsensor_info.pre.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
		if (framerate == 0)
			return ERROR_NONE;
		frame_length = imgsensor_info.normal_video.pclk /
				framerate * 10 /
				imgsensor_info.normal_video.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.normal_video.framelength)
		? (frame_length - imgsensor_info.normal_video.framelength)
		: 0;
		imgsensor.frame_length =
			imgsensor_info.normal_video.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
	if (imgsensor.current_fps != imgsensor_info.cap.max_framerate)
		pr_debug(
			"Warning: current_fps %d fps is not support, so use cap's setting: %d fps!\n"
			, framerate, imgsensor_info.cap.max_framerate/10);
		frame_length = imgsensor_info.cap.pclk / framerate * 10
				/ imgsensor_info.cap.linelength;
		spin_lock(&imgsensor_drv_lock);
			imgsensor.dummy_line =
			(frame_length > imgsensor_info.cap.framelength)
			  ? (frame_length - imgsensor_info.cap.framelength) : 0;
			imgsensor.frame_length =
				imgsensor_info.cap.framelength
				+ imgsensor.dummy_line;
			imgsensor.min_frame_length = imgsensor.frame_length;
			spin_unlock(&imgsensor_drv_lock);

		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		frame_length = imgsensor_info.hs_video.pclk / framerate * 10
				/ imgsensor_info.hs_video.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.hs_video.framelength)
			  ? (frame_length - imgsensor_info.hs_video.framelength)
			  : 0;
		imgsensor.frame_length =
			imgsensor_info.hs_video.framelength
				+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_SLIM_VIDEO:
		frame_length = imgsensor_info.slim_video.pclk / framerate * 10
			/ imgsensor_info.slim_video.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.slim_video.framelength)
			? (frame_length - imgsensor_info.slim_video.framelength)
			: 0;
		imgsensor.frame_length =
			imgsensor_info.slim_video.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_CUSTOM1:
		frame_length = imgsensor_info.custom1.pclk / framerate * 10
			/ imgsensor_info.custom1.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.custom1.framelength)
			? (frame_length - imgsensor_info.custom1.framelength)
			: 0;
		imgsensor.frame_length =
			imgsensor_info.custom1.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_CUSTOM2:
		frame_length = imgsensor_info.custom2.pclk / framerate * 10
			/ imgsensor_info.custom2.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.custom2.framelength)
			? (frame_length - imgsensor_info.custom2.framelength)
			: 0;
		imgsensor.frame_length =
			imgsensor_info.custom2.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	case MSDK_SCENARIO_ID_CUSTOM3:
		frame_length = imgsensor_info.custom1.pclk / framerate * 10
			/ imgsensor_info.custom3.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.custom3.framelength)
			? (frame_length - imgsensor_info.custom3.framelength)
			: 0;
		imgsensor.frame_length =
			imgsensor_info.custom3.framelength
			+ imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		break;
	default:  /*coding with  preview scenario by default*/
		frame_length = imgsensor_info.pre.pclk / framerate * 10
			/ imgsensor_info.pre.linelength;
		spin_lock(&imgsensor_drv_lock);
		imgsensor.dummy_line =
			(frame_length > imgsensor_info.pre.framelength)
			? (frame_length - imgsensor_info.pre.framelength) : 0;
		imgsensor.frame_length =
			imgsensor_info.pre.framelength + imgsensor.dummy_line;
		imgsensor.min_frame_length = imgsensor.frame_length;
		spin_unlock(&imgsensor_drv_lock);
		if (imgsensor.frame_length > imgsensor.shutter)
			set_dummy();
		pr_debug("error scenario_id = %d, we use preview scenario\n",
			scenario_id);
		break;
	}
	return ERROR_NONE;
}


static kal_uint32 get_default_framerate_by_scenario(
		enum MSDK_SCENARIO_ID_ENUM scenario_id, MUINT32 *framerate)
{
	pr_debug("scenario_id = %d\n", scenario_id);

	switch (scenario_id) {
	case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		*framerate = imgsensor_info.pre.max_framerate;
		break;
	case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
		*framerate = imgsensor_info.normal_video.max_framerate;
		break;
	case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
		*framerate = imgsensor_info.cap.max_framerate;
		break;
	case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		*framerate = imgsensor_info.hs_video.max_framerate;
		break;
	case MSDK_SCENARIO_ID_SLIM_VIDEO:
		*framerate = imgsensor_info.slim_video.max_framerate;
		break;
	case MSDK_SCENARIO_ID_CUSTOM1:
		*framerate = imgsensor_info.custom1.max_framerate;
		break;
	case MSDK_SCENARIO_ID_CUSTOM2:
		*framerate = imgsensor_info.custom2.max_framerate;
		break;
	case MSDK_SCENARIO_ID_CUSTOM3:
		*framerate = imgsensor_info.custom3.max_framerate;
		break;
	default:
		break;
	}

	return ERROR_NONE;
}

static kal_uint32 set_test_pattern_mode(kal_bool enable)
{
	pr_debug("set_test_pattern_mode enable: %d", enable);

	if (enable) {
		write_cmos_sensor(0x0b04, 0x00D9);
		write_cmos_sensor(0x0C0a, 0x0100);
	} else {
		write_cmos_sensor(0x0b04, 0x009C);
		write_cmos_sensor(0x0C0a, 0x0000);
	}
	spin_lock(&imgsensor_drv_lock);
	imgsensor.test_pattern = enable;
	spin_unlock(&imgsensor_drv_lock);
	return ERROR_NONE;
}

static kal_uint16 read_eeprom(kal_uint32 addr)
{
	kal_uint16 get_byte = 0;
	char pusendcmd[2] = {(char)(addr >> 8), (char)(addr & 0xFF) };

	iReadRegI2C(pusendcmd, 2, (u8 *)&get_byte, 1, 0xA8);
	return get_byte;
}

static void read_4cell_data_from_eeprom(char *data)
{
	int i = 0x0;
	int j = 0;
	int sum = 0 , checksum;

	for(i = FOUR_CELL_QSC_START,j = 0; i <= FOUR_CELL_QSC_END; i++,j++) {
		data[j] = read_eeprom(i);
		sum = (sum + data[j]) % 255;
	}
#if 0
	printk("-----------QSC_START-----------");
	for(j = 0; j <= FOUR_CELL_QSC_END - FOUR_CELL_QSC_START; j++) {
		printk("QSC_NO_%d = %d" , j , data[j]);
	}
	printk("-----------QSC_END-----------");
#endif
	checksum = read_eeprom(FOUR_CELL_QSC_CHECKSUM);
	printk("QSC_TAG: QSC data sum = %d , QSC checksum in reg = %d", sum , checksum);
}

static kal_uint32 feature_control(MSDK_SENSOR_FEATURE_ENUM feature_id,
				 UINT8 *feature_para, UINT32 *feature_para_len)
{
	UINT16 *feature_return_para_16 = (UINT16 *) feature_para;
	UINT16 *feature_data_16 = (UINT16 *) feature_para;
	UINT32 *feature_return_para_32 = (UINT32 *) feature_para;
	UINT32 *feature_data_32 = (UINT32 *) feature_para;
	unsigned long long *feature_data = (unsigned long long *) feature_para;
	/* unsigned long long *feature_return_para
	 *  = (unsigned long long *) feature_para;
	 */
	struct SENSOR_WINSIZE_INFO_STRUCT *wininfo;
#if 0
	struct SET_PD_BLOCK_INFO_T *PDAFinfo;
	struct SENSOR_VC_INFO_STRUCT *pvcinfo;
#endif
	/* SET_SENSOR_AWB_GAIN *pSetSensorAWB
	 *  = (SET_SENSOR_AWB_GAIN *)feature_para;
	 */
	MSDK_SENSOR_REG_INFO_STRUCT *sensor_reg_data
		= (MSDK_SENSOR_REG_INFO_STRUCT *) feature_para;

	/*pr_debug("feature_id = %d\n", feature_id);*/
	switch (feature_id) {
	case SENSOR_FEATURE_GET_GAIN_RANGE_BY_SCENARIO:
		*(feature_data + 1) = imgsensor_info.min_gain;
		*(feature_data + 2) = imgsensor_info.max_gain;
		break;
	case SENSOR_FEATURE_GET_BASE_GAIN_ISO_AND_STEP:
		*(feature_data + 0) = imgsensor_info.min_gain_iso;
		*(feature_data + 1) = imgsensor_info.gain_step;
		*(feature_data + 2) = imgsensor_info.gain_type;
		break;
	case SENSOR_FEATURE_GET_MIN_SHUTTER_BY_SCENARIO:
		*(feature_data + 1) = imgsensor_info.min_shutter;
		*(feature_data + 2) = imgsensor_info.exp_step;
		break;
	case SENSOR_FEATURE_GET_PIXEL_CLOCK_FREQ_BY_SCENARIO:
		switch (*feature_data) {
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.cap.pclk;
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.normal_video.pclk;
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.hs_video.pclk;
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.slim_video.pclk;
			break;
		case MSDK_SCENARIO_ID_CUSTOM1:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom1.pclk;
			break;
		case MSDK_SCENARIO_ID_CUSTOM2:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom2.pclk;
			break;
		case MSDK_SCENARIO_ID_CUSTOM3:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom3.pclk;
			break;
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		default:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.pre.pclk;
			break;
		}
		break;
	case SENSOR_FEATURE_GET_4CELL_DATA:/*get 4 cell data from eeprom*/
	{
		/*get 4 cell data from eeprom*/
		int type = (kal_uint16)(*feature_data);
		char *data = (char *)(uintptr_t)(*(feature_data+1));

		/*only copy QSC calibration data*/
		if (type == FOUR_CELL_CAL_TYPE_GAIN_TBL) {
			memset(data, 0, FOUR_CELL_QSC_SIZE);
			read_4cell_data_from_eeprom(data);
		}
		break;
	}
	break;

	/*add for ITS--sensor_fusion*/
	case SENSOR_FEATURE_GET_OFFSET_TO_START_OF_EXPOSURE:
		*(MUINT32 *)(uintptr_t)(*(feature_data + 1)) = -26475000;
		break;

	case SENSOR_FEATURE_GET_PERIOD_BY_SCENARIO:
		switch (*feature_data) {
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.cap.framelength << 16)
				+ imgsensor_info.cap.linelength;
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.normal_video.framelength << 16)
				+ imgsensor_info.normal_video.linelength;
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.hs_video.framelength << 16)
				+ imgsensor_info.hs_video.linelength;
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.slim_video.framelength << 16)
				+ imgsensor_info.slim_video.linelength;
			break;
		case MSDK_SCENARIO_ID_CUSTOM1:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.custom1.framelength << 16)
				+ imgsensor_info.custom1.linelength;
			break;
		case MSDK_SCENARIO_ID_CUSTOM2:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.custom2.framelength << 16)
				+ imgsensor_info.custom2.linelength;
			break;
		case MSDK_SCENARIO_ID_CUSTOM3:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.custom3.framelength << 16)
				+ imgsensor_info.custom3.linelength;
			break;
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		default:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
			= (imgsensor_info.pre.framelength << 16)
				+ imgsensor_info.pre.linelength;
			break;
		}
		break;

	case SENSOR_FEATURE_GET_PERIOD:
		*feature_return_para_16++ = imgsensor.line_length;
		*feature_return_para_16 = imgsensor.frame_length;
		*feature_para_len = 4;
		break;
	case SENSOR_FEATURE_GET_PIXEL_CLOCK_FREQ:
		*feature_return_para_32 = imgsensor.pclk;
		*feature_para_len = 4;
		break;
	case SENSOR_FEATURE_SET_ESHUTTER:
		 set_shutter(*feature_data);
		break;
	case SENSOR_FEATURE_SET_NIGHTMODE:
		 /* night_mode((BOOL) *feature_data); */
		break;
	case SENSOR_FEATURE_SET_GAIN:
		set_gain((UINT16) *feature_data);
		break;
	case SENSOR_FEATURE_SET_FLASHLIGHT:
		break;
	case SENSOR_FEATURE_SET_ISP_MASTER_CLOCK_FREQ:
		break;
	case SENSOR_FEATURE_SET_REGISTER:
		write_cmos_sensor_8(sensor_reg_data->RegAddr,
				    sensor_reg_data->RegData);
		break;
	case SENSOR_FEATURE_GET_REGISTER:
		sensor_reg_data->RegData =
			read_cmos_sensor_8(sensor_reg_data->RegAddr);
		break;
	case SENSOR_FEATURE_GET_LENS_DRIVER_ID:
		/*get the lens driver ID from EEPROM
		 * or just return LENS_DRIVER_ID_DO_NOT_CARE
		 * if EEPROM does not exist in camera module.
		 */
		*feature_return_para_32 = LENS_DRIVER_ID_DO_NOT_CARE;
		*feature_para_len = 4;
		break;
	case SENSOR_FEATURE_SET_VIDEO_MODE:
		set_video_mode(*feature_data);
		break;
	case SENSOR_FEATURE_CHECK_SENSOR_ID:
		get_imgsensor_id(feature_return_para_32);
		break;
	case SENSOR_FEATURE_SET_AUTO_FLICKER_MODE:
		set_auto_flicker_mode((BOOL)*feature_data_16,
				      *(feature_data_16+1));
		break;
	case SENSOR_FEATURE_SET_MAX_FRAME_RATE_BY_SCENARIO:
		 set_max_framerate_by_scenario(
				(enum MSDK_SCENARIO_ID_ENUM)*feature_data,
				*(feature_data+1));
		break;
	case SENSOR_FEATURE_GET_DEFAULT_FRAME_RATE_BY_SCENARIO:
		 get_default_framerate_by_scenario(
				(enum MSDK_SCENARIO_ID_ENUM)*(feature_data),
				(MUINT32 *)(uintptr_t)(*(feature_data+1)));
		break;
	case SENSOR_FEATURE_GET_PDAF_DATA:
		pr_debug("SENSOR_FEATURE_GET_PDAF_DATA\n");
		break;
	case SENSOR_FEATURE_SET_TEST_PATTERN:
		set_test_pattern_mode((BOOL)*feature_data);
		break;
	case SENSOR_FEATURE_GET_TEST_PATTERN_CHECKSUM_VALUE:
		/* for factory mode auto testing */
		*feature_return_para_32 = imgsensor_info.checksum_value;
		*feature_para_len = 4;
		break;
	case SENSOR_FEATURE_SET_FRAMERATE:
		pr_debug("current fps :%d\n", (UINT32)*feature_data_32);
		spin_lock(&imgsensor_drv_lock);
		imgsensor.current_fps = *feature_data_32;
		spin_unlock(&imgsensor_drv_lock);
		break;
	case SENSOR_FEATURE_SET_HDR:
		pr_debug("ihdr enable :%d\n", (BOOL)*feature_data_32);
		spin_lock(&imgsensor_drv_lock);
		imgsensor.ihdr_mode = *feature_data_32;
		spin_unlock(&imgsensor_drv_lock);
		break;
	case SENSOR_FEATURE_GET_CROP_INFO:
	#if 0
		pr_debug("SENSOR_FEATURE_GET_CROP_INFO scenarioId:%d\n",
			(UINT32)*feature_data);
	#endif
		wininfo =
	(struct SENSOR_WINSIZE_INFO_STRUCT *)(uintptr_t)(*(feature_data+1));

		switch (*feature_data_32) {
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			memcpy((void *)wininfo,
				(void *)&imgsensor_winsize_info[1],
				sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
			memcpy((void *)wininfo,
				(void *)&imgsensor_winsize_info[2],
				sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[3],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[4],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_CUSTOM1:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[5],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_CUSTOM2:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[6],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_CUSTOM3:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[7],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		default:
			memcpy((void *)wininfo,
			(void *)&imgsensor_winsize_info[0],
			sizeof(struct SENSOR_WINSIZE_INFO_STRUCT));
			break;
		}
		break;
#if 0
	case SENSOR_FEATURE_GET_PDAF_INFO:
		pr_debug("SENSOR_FEATURE_GET_PDAF_INFO scenarioId:%d\n",
			(UINT16) *feature_data);
		PDAFinfo =
		  (struct SET_PD_BLOCK_INFO_T *)(uintptr_t)(*(feature_data+1));
		switch (*feature_data) {
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			imgsensor_pd_info_binning.i4BlockNumX = 0;
			imgsensor_pd_info_binning.i4BlockNumY = 0;
			memcpy((void *)PDAFinfo,
				(void *)&imgsensor_pd_info_binning,
				sizeof(struct SET_PD_BLOCK_INFO_T));
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW: 
			imgsensor_pd_info_binning.i4BlockNumX = 0;
			imgsensor_pd_info_binning.i4BlockNumY = 0;
			memcpy((void *)PDAFinfo,
				(void *)&imgsensor_pd_info_binning,
				sizeof(struct SET_PD_BLOCK_INFO_T));
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			imgsensor_pd_info_binning.i4BlockNumX = 0;
			imgsensor_pd_info_binning.i4BlockNumY = 0;
			memcpy((void *)PDAFinfo,
				(void *)&imgsensor_pd_info_binning,
				sizeof(struct SET_PD_BLOCK_INFO_T));
			break;
		default:
			break;
		}
		break;
	case SENSOR_FEATURE_GET_SENSOR_PDAF_CAPACITY:
		pr_debug(
		"SENSOR_FEATURE_GET_SENSOR_PDAF_CAPACITY scenarioId:%d\n",
			(UINT16) *feature_data);
		/*PDAF capacity enable or not, 2p8 only full size support PDAF*/
		switch (*feature_data) {
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1)) = 0;
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data+1)) = 1;
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		default:
			*(MUINT32 *)(uintptr_t)(*(feature_data+1)) = 0;
			break;
		}
		break;
	case SENSOR_FEATURE_GET_PDAF_REG_SETTING:
		pr_debug("SENSOR_FEATURE_GET_PDAF_REG_SETTING %d",
			(*feature_para_len));
		hi1634Q_get_pdaf_reg_setting((*feature_para_len) / sizeof(UINT32)
					   , feature_data_16);
		break;
	case SENSOR_FEATURE_SET_PDAF_REG_SETTING:
		pr_debug("SENSOR_FEATURE_SET_PDAF_REG_SETTING %d",
			(*feature_para_len));
		hi1634Q_set_pdaf_reg_setting((*feature_para_len) / sizeof(UINT32)
					   , feature_data_16);
		break;
	case SENSOR_FEATURE_SET_PDAF:
		pr_debug("PDAF mode :%d\n", *feature_data_16);
		imgsensor.pdaf_mode = *feature_data_16;
		break;
#endif
	case SENSOR_FEATURE_SET_AWB_GAIN:
		break;
	case SENSOR_FEATURE_SET_LSC_TBL:
		break;
	case SENSOR_FEATURE_GET_AWB_REQ_BY_SCENARIO:
		break;

	case SENSOR_FEATURE_SET_IHDR_SHUTTER_GAIN:
		pr_debug("SENSOR_SET_SENSOR_IHDR LE=%d, SE=%d, Gain=%d\n",
			(UINT16)*feature_data,
			(UINT16)*(feature_data+1),
			(UINT16)*(feature_data+2));
		break;
	case SENSOR_FEATURE_SET_SHUTTER_FRAME_TIME:
		set_shutter_frame_length((UINT16) (*feature_data),
					(UINT16) (*(feature_data + 1)),
					(BOOL) (*(feature_data + 2)));
		break;
	case SENSOR_FEATURE_GET_FRAME_CTRL_INFO_BY_SCENARIO:
		/*
		 * 1, if driver support new sw frame sync
		 * set_shutter_frame_length() support third para auto_extend_en
		 */
		*(feature_data + 1) = 1;
		/* margin info by scenario */
		*(feature_data + 2) = imgsensor_info.margin;
		break;
	case SENSOR_FEATURE_SET_HDR_SHUTTER:
		pr_debug("SENSOR_FEATURE_SET_HDR_SHUTTER LE=%d, SE=%d\n",
			(UINT16)*feature_data, (UINT16)*(feature_data+1));
		#if 0
		ihdr_write_shutter((UINT16)*feature_data,
				   (UINT16)*(feature_data+1));
		#endif
		break;
	case SENSOR_FEATURE_SET_STREAMING_SUSPEND:
		pr_debug("SENSOR_FEATURE_SET_STREAMING_SUSPEND\n");
		streaming_control(KAL_FALSE);
		break;
	case SENSOR_FEATURE_SET_STREAMING_RESUME:
		pr_debug("SENSOR_FEATURE_SET_STREAMING_RESUME, shutter:%llu\n",
			*feature_data);
		if (*feature_data != 0)
			set_shutter(*feature_data);
		streaming_control(KAL_TRUE);
		break;
	case SENSOR_FEATURE_GET_BINNING_TYPE:
		switch (*(feature_data + 1)) {
		case MSDK_SCENARIO_ID_CUSTOM3:
		case MSDK_SCENARIO_ID_CUSTOM1:
		case MSDK_SCENARIO_ID_CUSTOM2:
			*feature_return_para_32 = 1; /* NON */
			break;
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		default:
			//*feature_return_para_32 = 1; /*BINNING_SUM*/
			*feature_return_para_32 = 2; /*BINNING_AVERAGED*/
			break;
		}
		pr_debug("SENSOR_FEATURE_GET_BINNING_TYPE AE_binning_type:%d,\n",
			*feature_return_para_32);
		*feature_para_len = 4;

		break;
	case SENSOR_FEATURE_GET_MIPI_PIXEL_RATE:
	{
		switch (*feature_data) {
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.cap.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.normal_video.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.hs_video.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.slim_video.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_CUSTOM1:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom1.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_CUSTOM2:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom2.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_CUSTOM3:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.custom3.mipi_pixel_rate;
			break;
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		default:
			*(MUINT32 *)(uintptr_t)(*(feature_data + 1))
				= imgsensor_info.pre.mipi_pixel_rate;
			break;
		}
	}
break;

#if 0
	case SENSOR_FEATURE_GET_VC_INFO:
		pvcinfo = (struct SENSOR_VC_INFO_STRUCT *)(uintptr_t)(*(feature_data+1));

		switch (*feature_data_32) {
		case MSDK_SCENARIO_ID_CAMERA_PREVIEW:
		case MSDK_SCENARIO_ID_CAMERA_CAPTURE_JPEG:
			memcpy((void *)pvcinfo, (void *)&SENSOR_VC_INFO[0],
				sizeof(struct SENSOR_VC_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_HIGH_SPEED_VIDEO:
			memcpy((void *)pvcinfo, (void *)&SENSOR_VC_INFO[4],
				sizeof(struct SENSOR_VC_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_VIDEO_PREVIEW:
			memcpy((void *)pvcinfo, (void *)&SENSOR_VC_INFO[1],
				sizeof(struct SENSOR_VC_INFO_STRUCT));
			break;
		case MSDK_SCENARIO_ID_SLIM_VIDEO:
			memcpy((void *)pvcinfo, (void *)&SENSOR_VC_INFO[3],
				sizeof(struct SENSOR_VC_INFO_STRUCT));
			break;
		default:
			pr_info("error: get wrong vc_INFO id = %d",
			*feature_data_32);
			break;
		}
	break;
#endif
	default:
		break;
	}
	return ERROR_NONE;
} /* feature_control() */

static struct SENSOR_FUNCTION_STRUCT sensor_func = {
	open,
	get_info,
	get_resolution,
	feature_control,
	control,
	close
};

UINT32 HI1631Q_MIPI_RAW_SensorInit(struct SENSOR_FUNCTION_STRUCT **pfFunc)
{
	/* To Do : Check Sensor status here */
	if (pfFunc != NULL)
		*pfFunc = &sensor_func;
	return ERROR_NONE;
} /* HI1631Q_MIPI_RAW_SensorInit */
