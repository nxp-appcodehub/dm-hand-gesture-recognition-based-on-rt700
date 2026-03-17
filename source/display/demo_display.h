/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef DISPLAY_DEMO_DISPLAY_H_
#define DISPLAY_DEMO_DISPLAY_H_

#include "display_support.h"
#include "lowlatencyblockpool.h"

#define APP_BUFFER_COUNT 2
#define DEFAULT_SIZE     256.0f;
#define JPG_WIDTH 640
#define JPG_HEIGHT 480
#define RGB_BUFFER_SIZE (JPG_WIDTH * JPG_HEIGHT * 3)
#define OFFSET_X ((DEMO_PANEL_WIDTH - JPG_WIDTH)/2)

#define JPG_SIZE (1024*100)
#define JPG_CNT (3)
#define JPEG_DIS_ID	0
#define JPEG_EIQ_ID	1
#define JPEG_POOL_ITEMS	2

#define IMG_FORMAT_JPG 0
#define IMG_FORMAT_YUV422 1
#define IMG_FORMAT_RGB888 2
#define IMG_FORMAT_RGB565 3

#define PALM_MODEL_IN_W	192
#define PALM_MODEL_IN_H	192

#define LANDMARK_MODEL_IN_W	224
#define LANDMARK_MODEL_IN_H	224

#define MSG_RESIZE_REQ_CMD  (0)
#define MSG_RESIZE_RES_CMD  (1)
#define MSG_ROTATE_REQ_CMD  (2)
#define MSG_ROTATE_RES_CMD  (3)
#define MSG_FRAME_REQ_CMD   (4)
#define MSG_FRAME_RES_CMD   (5)
#define MSG_REDRAW_CMD		(6)
#define MSG_VGLITE_INIT_COMPLETE_CMD (7)
typedef struct rotate_matrix
{
	int32_t rect_left;
	int32_t rect_top;
	int32_t rect_width;
	int32_t rect_height;
	float angle;
	float saved_rotated_matrix[9];
}rotate_matrix_t;

typedef struct dis_msg_strcut
{

	uint32_t cmd;
	uint32_t src_w;
	uint32_t src_h;
	uint32_t dst_w;
	uint32_t dst_h;
	uint32_t src_stride;
	uint32_t dst_stride;
	uint32_t src_format;
	uint32_t dst_format;
	uint32_t src_addr;
	uint32_t dst_addr;

	int16_t lm_kps[21][2];
	uint32_t gesture_type;
	uint32_t lm_fps;
	uint32_t has_hand;
	float left_hand;

	//palm debug
	int32_t palm_pos[4];
	int32_t palm_angle;
	int32_t palm_kps[2][2];
	//landmark debug
	int16_t dbg_lm_kps[21][2];

	rotate_matrix_t rotate;
}dis_msg_strcut_t;

void demo_display_init();
void demo_display_buffer_list_init();
void cam_pruduce_jpg(uint8_t idx, uint8_t *pBuf, uint32_t size, uint8_t img_type);
void send_req_to_dis_task(dis_msg_strcut_t *msg);
void send_res_to_eiq_task(dis_msg_strcut_t *msg);
#endif /* DISPLAY_DEMO_DISPLAY_H_ */
