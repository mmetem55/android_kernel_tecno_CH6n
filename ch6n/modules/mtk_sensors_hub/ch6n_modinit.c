// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
int __init ch6n_init_hwmon_sensor_attributes_sensor_attr(void);
int __init ch6n_init_hwmon_sensor_event_sensor_event(void);
int __init ch6n_init_alsps_alsps_2(void);
int __init ch6n_init_sensorHub_SCP_nanoHub_SCP_nanoHub(void);
int __init ch6n_init_hwmon_sensor_list_sensor_list(void);
int __init ch6n_init_alsps_alspshub_alspshub(void);
int __init ch6n_init_accelerometer_accelhub_accelhub(void);
int __init ch6n_init_step_counter_stepsignhub_stepsignhub(void);
int __init ch6n_init_situation_wake_gesture_wake_gesture(void);
int __init ch6n_init_situation_motion_detect_motion_detect(void);
int __init ch6n_init_situation_tilt_detector_tiltdetecthub(void);
int __init ch6n_init_alsps_alsps(void);
int __init ch6n_init_alsps_aal_control(void);
int __init ch6n_init_accelerometer_accel(void);
int __init ch6n_init_step_counter_step_counter(void);
int __init ch6n_init_situation_situation(void);
int __init ch6n_init_sensorfusion_fusion(void);

/* stock initcall order: the hub drivers register before the class drivers probe them */
static int __init ch6n_modinit(void)
{
	int ret;

	ret = ch6n_init_hwmon_sensor_attributes_sensor_attr();
	if (ret)
		pr_err("ch6n_init_hwmon_sensor_attributes_sensor_attr failed %d\n", ret);
	ret = ch6n_init_hwmon_sensor_event_sensor_event();
	if (ret)
		pr_err("ch6n_init_hwmon_sensor_event_sensor_event failed %d\n", ret);
	ret = ch6n_init_alsps_alsps_2();
	if (ret)
		pr_err("ch6n_init_alsps_alsps_2 failed %d\n", ret);
	ret = ch6n_init_sensorHub_SCP_nanoHub_SCP_nanoHub();
	if (ret)
		pr_err("ch6n_init_sensorHub_SCP_nanoHub_SCP_nanoHub failed %d\n", ret);
	ret = ch6n_init_hwmon_sensor_list_sensor_list();
	if (ret)
		pr_err("ch6n_init_hwmon_sensor_list_sensor_list failed %d\n", ret);
	ret = ch6n_init_alsps_alspshub_alspshub();
	if (ret)
		pr_err("ch6n_init_alsps_alspshub_alspshub failed %d\n", ret);
	ret = ch6n_init_accelerometer_accelhub_accelhub();
	if (ret)
		pr_err("ch6n_init_accelerometer_accelhub_accelhub failed %d\n", ret);
	ret = ch6n_init_step_counter_stepsignhub_stepsignhub();
	if (ret)
		pr_err("ch6n_init_step_counter_stepsignhub_stepsignhub failed %d\n", ret);
	ret = ch6n_init_situation_wake_gesture_wake_gesture();
	if (ret)
		pr_err("ch6n_init_situation_wake_gesture_wake_gesture failed %d\n", ret);
	ret = ch6n_init_situation_motion_detect_motion_detect();
	if (ret)
		pr_err("ch6n_init_situation_motion_detect_motion_detect failed %d\n", ret);
	ret = ch6n_init_situation_tilt_detector_tiltdetecthub();
	if (ret)
		pr_err("ch6n_init_situation_tilt_detector_tiltdetecthub failed %d\n", ret);
	ret = ch6n_init_alsps_alsps();
	if (ret)
		pr_err("ch6n_init_alsps_alsps failed %d\n", ret);
	ret = ch6n_init_alsps_aal_control();
	if (ret)
		pr_err("ch6n_init_alsps_aal_control failed %d\n", ret);
	ret = ch6n_init_accelerometer_accel();
	if (ret)
		pr_err("ch6n_init_accelerometer_accel failed %d\n", ret);
	ret = ch6n_init_step_counter_step_counter();
	if (ret)
		pr_err("ch6n_init_step_counter_step_counter failed %d\n", ret);
	ret = ch6n_init_situation_situation();
	if (ret)
		pr_err("ch6n_init_situation_situation failed %d\n", ret);
	ret = ch6n_init_sensorfusion_fusion();
	if (ret)
		pr_err("ch6n_init_sensorfusion_fusion failed %d\n", ret);
	return 0;
}
static void __exit ch6n_modexit(void)
{
}
module_init(ch6n_modinit);
module_exit(ch6n_modexit);
MODULE_LICENSE("GPL");
