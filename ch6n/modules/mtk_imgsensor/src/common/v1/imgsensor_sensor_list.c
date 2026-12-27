/*
 * Copyright (C) 2017 MediaTek Inc.
 * Copyright (C) 2021 XiaoMi, Inc.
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

#include "kd_imgsensor.h"
#include "imgsensor_sensor_list.h"

/* Add Sensor Init function here
 * Note:
 * 1. Add by the resolution from ""large to small"", due to large sensor
 *    will be possible to be main sensor.
 *    This can avoid I2C error during searching sensor.
 * 2. This should be the same as
 *     mediatek\custom\common\hal\imgsensor\src\sensorlist.cpp
 */
/*
 * CH6n stock list (kdSensorList of the Transsion CH6n 4.14 image, same order):
 * s5kgm1st (main), hi1631q, gc02m1, gc02m1b
 */
struct IMGSENSOR_INIT_FUNC_LIST kdSensorList[MAX_NUM_OF_SUPPORT_SENSOR] = {
#if defined(S5KGM1ST_MIPI_RAW)
	{S5KGM1ST_SENSOR_ID, SENSOR_DRVNAME_S5KGM1ST_MIPI_RAW, S5KGM1ST_MIPI_RAW_SensorInit},
#endif
#if defined(HI1631Q_MIPI_RAW)
	{HI1631Q_SENSOR_ID, SENSOR_DRVNAME_HI1631Q_MIPI_RAW, HI1631Q_MIPI_RAW_SensorInit},
#endif
#if defined(GC02M1_MIPI_RAW)
	{GC02M1_SENSOR_ID, SENSOR_DRVNAME_GC02M1_MIPI_RAW, GC02M1_MIPI_RAW_SensorInit},
#endif
#if defined(GC02M1B_MIPI_RAW)
	{GC02M1B_STOCK_SENSOR_ID, SENSOR_DRVNAME_GC02M1B_STOCK_MIPI_RAW, GC02M1B_MIPI_RAW_SensorInit},
#endif
	/*  ADD sensor driver before this line */
	{0, {0}, NULL}, /* end of list */
};
