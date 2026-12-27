/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The vendor 4.19 V4L2 core knew the names and types of the MediaTek control
 * IDs. The GKI core does not and fails open() with -ERANGE, so describe them
 * here as custom controls.
 */
#ifndef __CH6N_VCODEC_CTRL_H__
#define __CH6N_VCODEC_CTRL_H__
#include <ch6n/vendor/linux/v4l2-mtk.h>
#include <media/v4l2-ctrls.h>

static inline struct v4l2_ctrl *
ch6n_ctrl_new_std(struct v4l2_ctrl_handler *hdl, const struct v4l2_ctrl_ops *ops,
		  u32 id, s64 min, s64 max, u64 step, s64 def)
{
	struct v4l2_ctrl_config cfg = {
		.ops = ops,
		.id = id,
		.name = "MTK codec control",
		.type = V4L2_CTRL_TYPE_INTEGER,
		.min = min,
		.max = max,
		.step = step,
		.def = def,
	};

	if (id < V4L2_CID_MPEG_MTK_BASE || id >= V4L2_CID_MPEG_MTK_BASE + 0x100)
		return v4l2_ctrl_new_std(hdl, ops, id, min, max, step, def);

	switch (id) {
	case V4L2_CID_MPEG_MTK_FRAME_INTERVAL:
	case V4L2_CID_MPEG_MTK_ASPECT_RATIO:
	case V4L2_CID_MPEG_MTK_FIX_BUFFERS:
	case V4L2_CID_MPEG_MTK_FIX_BUFFERS_SVP:
		cfg.flags = V4L2_CTRL_FLAG_READ_ONLY;
		break;
	case V4L2_CID_MPEG_MTK_CRC_PATH:
	case V4L2_CID_MPEG_MTK_GOLDEN_PATH:
		cfg.type = V4L2_CTRL_TYPE_STRING;
		cfg.flags = V4L2_CTRL_FLAG_WRITE_ONLY;
		break;
	case V4L2_CID_MPEG_MTK_DECODE_MODE:
	case V4L2_CID_MPEG_MTK_FRAME_SIZE:
	case V4L2_CID_MPEG_MTK_FIXED_MAX_FRAME_BUFFER:
	case V4L2_CID_MPEG_MTK_SET_WAIT_KEY_FRAME:
	case V4L2_CID_MPEG_MTK_OPERATING_RATE:
	case V4L2_CID_MPEG_MTK_SEC_DECODE:
	case V4L2_CID_MPEG_MTK_SEC_ENCODE:
	case V4L2_CID_MPEG_MTK_QUEUED_FRAMEBUF_COUNT:
		cfg.flags = V4L2_CTRL_FLAG_WRITE_ONLY;
		break;
	}

	return v4l2_ctrl_new_custom(hdl, &cfg, NULL);
}

#define v4l2_ctrl_new_std ch6n_ctrl_new_std
#endif
