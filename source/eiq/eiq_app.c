/*
#include <eiq/eiq_app.h>
#include <eiq/image.h>
#include <eiq/image_utils.h>
#include <eiq/model.h>
#include <eiq/output_postproc.h>
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <sys/time.h>
#include "board_init.h"
#include "demo_config.h"
#include "demo_info.h"
#include "fsl_debug_console.h"
#include "FreeRTOS.h"
#include "demo_display.h"
#include "fsl_os_abstraction.h"
#include "model.h"
#include "hand_landmark_output.h"
#include "palm_detector_post_processing.h"

extern uint8_t palm_model_buffer[PALM_MODEL_IN_W*PALM_MODEL_IN_H*3];
extern uint8_t landmark_model_buffer[LANDMARK_MODEL_IN_W*LANDMARK_MODEL_IN_H*3];

void gesture_classify(hand_landmark_output_t *hand_landmark_out,int *gesture_type);

QueueHandle_t eiqQueue;
hand_landmark_output_t hand_landmark_out[MAX_PALMS];
palm_result_t palm_result[MAX_PALMS];
static int8_t model_run_state = 0;
palm_t raw_boxes[MODEL_OUTPUS];
float raw_scores[MODEL_OUTPUS];
static uint32_t getTime()
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

int TIMER_GetTimeInUS(void)
{
    int us = ((SystemCoreClock / 1000) - SysTick->VAL) / (SystemCoreClock / 1000000);
    us += xTaskGetTickCount() * 1000;
    return us;
}

extern char test_img_192[];

void palm_detector_inference(uint8_t *input_image,uint8_t *num_palms, uint32_t *detector_dur)
{
	int w,h,c,copy_h,offset_y,offset_x;
	uint8_t *input = GetModelInputAddrByID(PALM_MODEL,&w, &h,&c);
	uint32_t *input_32;
	uint32_t *image_32;
	tensor_dims_t outputDims;
    tensor_type_t outputType;
    uint32_t n_start;
	int invalid_boxes_num;
	//memcpy(palm_model_buffer,test_img_192, 192*192*3);

	image_32 = (uint32_t *)input_image ;
	input_32 = (uint32_t *)input;
	
	n_start = xTaskGetTickCount();

	for (int i=0;i<h;i++)
	{
		for (int j=0;j<(w*3)/4;j++)
		{
			*input_32 = (*(image_32 + j))^0x80808080;
			input_32 ++;
		}
		image_32 += PALM_MODEL_INPUT_W*3/4;

	}

	MODEL_RunInferenceByID(PALM_MODEL);
	invalid_boxes_num = decode_keypoints((palm_t*)raw_boxes, (float*)raw_scores, PALM_MODEL_IN_W, PALM_MODEL_IN_H);
	if (invalid_boxes_num <= 0)
	{
		*num_palms = 0;
		return ;
	}
		
	*num_palms = non_max_suppression((palm_t*)raw_boxes, (float*)raw_scores, invalid_boxes_num, 0.3, palm_result);
	get_area_croped(palm_result, 2.6f, 0.0f, -0.5f, JPG_WIDTH,JPG_HEIGHT,PALM_MODEL_IN_W,PALM_MODEL_IN_H);
	*detector_dur = xTaskGetTickCount() - n_start;

	return;
}

void landmark_model_inference(uint8_t *image, int *landmark_dur, int *cls_dur,hand_landmark_output_t *hand_landmark_out)
{
	int w,h,c,copy_h;
	uint8_t *input = GetModelInputAddrByID(LANDMARK_MODEL,&w, &h,&c);
	uint32_t *input_32;
	uint32_t *image_32;
	int n_start;
	
	//PRINTF("Model Input size: %d,%d,%d\r\n",w,h,c);
	n_start = xTaskGetTickCount();

	input_32 = (uint32_t *)(input);
	image_32 = (uint32_t *)image;
	//PRINTF("Model Input addr: %0x image addr=0x%x\r\n",input_32,image_32);
	for (int i=0;i<h;i++)
	{
		for (int j=0;j<(w*3)/4;j++)
		{
			*input_32 = (*(image_32 + j))^0x80808080;
			input_32 ++;
		}
		image_32 += LANDMARK_MODEL_IN_W*3/4;

	}
	

	MODEL_RunInferenceByID(LANDMARK_MODEL);
	*landmark_dur = xTaskGetTickCount() - n_start;
	n_start = xTaskGetTickCount();
	
	hand_landmark_deocde(hand_landmark_out);

	if (hand_landmark_out->has_hand > HAS_HAND_THRESHOLD)
	{
		hand_landmark_out->hand_valid = 1;
		n_start = xTaskGetTickCount();
		gesture_classify(hand_landmark_out, &hand_landmark_out->gesture_type);
		*cls_dur= xTaskGetTickCount() - n_start;
		//PRINTF("\r\n%d\r\n",hand_landmark_out.gesture_type);
	}
	else
	{
		hand_landmark_out->hand_valid = 0;
		//PRINTF("#");
	}
}

void calc_landmark_global_kps(hand_landmark_output_t *hand_landmark_out, rotate_matrix_t *rotate_matrix)
{
	#define KPS hand_landmark_out->global_keypoints

	float x,y;
	float matrix[3][3];

	if (hand_landmark_out->has_hand == 0)
		return;
	inverseMatrix((float(*)[3])(rotate_matrix->saved_rotated_matrix),matrix);

	for (int i=0;i<KP_NUM;i++)
	{
		// restore to the inference picture's w_h
		x = hand_landmark_out->f_global_keypoints[i][0];
		y = hand_landmark_out->f_global_keypoints[i][1];
		KPS[i][0] = (int16_t)(x * matrix[0][0] + y * matrix[0][1] + matrix[0][2]);
		KPS[i][1] = (int16_t)(x * matrix[1][0] + y * matrix[1][1] + matrix[1][2]);


	}

	hand_landmark_out->hand_valid = 1;
}

void gesture_classify(hand_landmark_output_t *hand_landmark_out,int *gesture_type)
{
	int w,h,c,copy_h;
	uint8_t *input_emb = GetModelInputAddrByID(EMBEDDER_MODEL,&w, &h,&c);
	uint8_t *output_emb = GetModelOutputAddrByID(EMBEDDER_MODEL);
	uint8_t *input_cls = GetModelInputAddrByID(CLASSIFIER_MODEL,&w, &h,&c);
	uint8_t *output_cls = GetModelOutputAddrByID(CLASSIFIER_MODEL);
	float *input_f;
	float *output_f;
	int n_start;

	input_f = (float *)input_emb;

	for (int i=0,j=0;i<21;i++,j += 3)
	{

		input_f[j] = hand_landmark_out->f_global_keypoints[i][0];
		input_f[j+1] = hand_landmark_out->f_global_keypoints[i][1];
		input_f[j+2] = hand_landmark_out->f_global_keypoints[i][2];

	}

	MODEL_RunInferenceByID(EMBEDDER_MODEL);
	input_f = (float *)input_cls;
	output_f = (float *)output_emb;
	for (int i=0;i<128;i++)
	{
		input_f[i] = output_f[i];
	}
	MODEL_RunInferenceByID(CLASSIFIER_MODEL);
	output_f = (float *)output_cls;
	float score = 0.0f;

	for (int i=0;i<8;i++)
	{
		if (output_f[i] > score)
		{
			score = output_f[i];
			*gesture_type = i;
		}
	}

	return;
}
extern void vGetTaskCPUUsage(void);
static void eiq_task(void *pvParameters)
{

	uint32_t startTime, time, n = 0, task_cnt=0, fps_x_1000, n_detector_dur=0;
	int n_landmark_dur=0, n_cls_dur=0;
	uint32_t n_landmark_dur_total = 0, n_cls_total = 0, n_detector_dur_total = 0;
	uint8_t n_num_palms = 0;
	uint8_t process_palm_idx = 0;
	dis_msg_strcut_t ulReceivedValue,uSendMSG;
	uint8_t vglite_inint_complete = 0;

	MODEL_Init_All();
	hand_landmark_init();
	generate_ssd_anchors();

	startTime = getTime();

	memset(&ulReceivedValue, 0x0, sizeof(dis_msg_strcut_t));
	memset(&uSendMSG, 0x0, sizeof(dis_msg_strcut_t));
	
	while(1)
	{
		if(xQueueReceive(eiqQueue, &ulReceivedValue, pdMS_TO_TICKS(400)) == pdTRUE)
		{

			//PRINTF("eIQ recv:%d\r\n",ulReceivedValue.cmd);
			if ((ulReceivedValue.cmd == MSG_FRAME_RES_CMD) && (model_run_state == 0))
			{//palm detector
				palm_detector_inference((uint8_t *)ulReceivedValue.dst_addr,&n_num_palms, &n_detector_dur);

				n_detector_dur_total += n_detector_dur;
				//PRINTF("Detect %d palms\r\n",n_num_palms);
				if ((n_num_palms > 0) && (n_num_palms <= MAX_PALMS))
				{
					#define PALM_SCALE_W	3.3f
					#define PALM_SCALE_H 2.5f

					if ((palm_result[0].score < PALM_SCORE_THRES))
						continue;
					process_palm_idx = 0;

					if (palm_result[process_palm_idx].palm.rect.x1 == 0.0f && palm_result[process_palm_idx].palm.rect.x2 == 0.0f)
						continue;
					uSendMSG.cmd  = MSG_ROTATE_REQ_CMD;
					uSendMSG.dst_addr = (uint32_t)landmark_model_buffer;
					uSendMSG.dst_format = IMG_FORMAT_RGB888;
					uSendMSG.dst_w = LANDMARK_MODEL_IN_W;
					uSendMSG.dst_h = LANDMARK_MODEL_IN_H;
					uSendMSG.dst_stride = uSendMSG.dst_w * 3;
					
					uSendMSG.palm_pos[0] = (int)palm_result[process_palm_idx].palm.rect.x1;
					uSendMSG.palm_pos[2] = (int)palm_result[process_palm_idx].palm.rect.x2;
					uSendMSG.palm_pos[1] = (int)palm_result[process_palm_idx].palm.rect.y1;
					uSendMSG.palm_pos[3] = (int)palm_result[process_palm_idx].palm.rect.y2;
					uSendMSG.palm_kps[0][0] = (int)palm_result[process_palm_idx].palm.keys[0][0];
					uSendMSG.palm_kps[0][1] = (int)palm_result[process_palm_idx].palm.keys[0][1];
					uSendMSG.palm_kps[1][0] = (int)palm_result[process_palm_idx].palm.keys[4][0];
					uSendMSG.palm_kps[1][1] = (int)palm_result[process_palm_idx].palm.keys[4][1];
					uSendMSG.palm_angle = (int )palm_result[process_palm_idx].rotation;

					uSendMSG.rotate.rect_left = (int)(palm_result[process_palm_idx].palm.rect.x1 * PALM_SCALE_W);
					uSendMSG.rotate.rect_top = (int)(palm_result[process_palm_idx].palm.rect.y1* PALM_SCALE_W);
					uSendMSG.rotate.rect_width = (int)((palm_result[process_palm_idx].palm.rect.x2 - palm_result[process_palm_idx].palm.rect.x1)* PALM_SCALE_W);
					uSendMSG.rotate.rect_height = (int)((palm_result[process_palm_idx].palm.rect.y2 - palm_result[process_palm_idx].palm.rect.y1)* PALM_SCALE_W);
					
					uSendMSG.rotate.angle = palm_result[process_palm_idx].rotation;

					n_num_palms = 1;
					model_run_state = 1;
					process_palm_idx ++;
					//PRINTF("send rotate to vglite %f, %f, %f %f\r\n",palm_result[0].palm.rect.x1,
					//		palm_result[0].palm.rect.y1,palm_result[0].palm.rect.x2,palm_result[0].palm.rect.y2);
				}
			}
			else if ((ulReceivedValue.cmd == MSG_ROTATE_RES_CMD) && (model_run_state == 1))
			{
				n++;
				landmark_model_inference((uint8_t *)ulReceivedValue.dst_addr,&n_landmark_dur,&n_cls_dur,&hand_landmark_out[0]);
				if (hand_landmark_out[0].hand_valid > 0)
				{
					for (int i=0;i<21;i++)
					{
						uSendMSG.dbg_lm_kps[i][0] = hand_landmark_out[0].global_keypoints[i][0];
						uSendMSG.dbg_lm_kps[i][1] = hand_landmark_out[0].global_keypoints[i][1];
					}
					
					calc_landmark_global_kps(&hand_landmark_out[0], &ulReceivedValue.rotate);
					
					for (int i=0;i<21;i++)
					{
						uSendMSG.lm_kps[i][0] = hand_landmark_out[0].global_keypoints[i][0];
						uSendMSG.lm_kps[i][1] = hand_landmark_out[0].global_keypoints[i][1];
					}
					uSendMSG.has_hand = 1;
					uSendMSG.left_hand = hand_landmark_out[0].left_hand;
					uSendMSG.gesture_type = hand_landmark_out[0].gesture_type;
					
					uSendMSG.cmd  = MSG_ROTATE_REQ_CMD;
					uSendMSG.dst_format = IMG_FORMAT_RGB888;
					uSendMSG.dst_w = LANDMARK_MODEL_IN_W;
					uSendMSG.dst_h = LANDMARK_MODEL_IN_H;
					uSendMSG.dst_stride = uSendMSG.dst_w * 3;
					uSendMSG.dst_addr = (uint32_t)landmark_model_buffer;
					model_run_state = 1;
				}
				else
				{
					uSendMSG.has_hand = 0;
					model_run_state = 0;
					uSendMSG.cmd = MSG_FRAME_REQ_CMD;
					uSendMSG.dst_addr = (uint32_t)palm_model_buffer;
					uSendMSG.dst_w = PALM_MODEL_IN_W;
					uSendMSG.dst_h = PALM_MODEL_IN_H;
				}

				uSendMSG.lm_fps = hand_landmark_out[0].fps;

				


				n_landmark_dur_total += n_landmark_dur;
				n_cls_total += n_cls_dur;

			}
			else if (ulReceivedValue.cmd == MSG_VGLITE_INIT_COMPLETE_CMD)
			{
				uSendMSG.dst_addr = (uint32_t)palm_model_buffer;
				uSendMSG.cmd = MSG_FRAME_REQ_CMD;
				uSendMSG.dst_w = PALM_MODEL_IN_W;
				uSendMSG.dst_h = PALM_MODEL_IN_H;

				vglite_inint_complete = 1;
			}
		}
		
		if (n >= 60)
		{
			time       = getTime() - startTime;
			fps_x_1000 = (n * 1000 * 1000) / time;
			PRINTF("eIQ %d frames in %d mSec: %d.%d FPS\r\nDetector Model Inf dur:%dms, Lanmark Model Inf dur:%dms, Cls Model Inf %dms\r\n",
				n, time, fps_x_1000 / 1000, fps_x_1000 % 1000,
				n_detector_dur_total/60,n_landmark_dur_total/60,n_cls_dur/60);
			n         = 0;
			hand_landmark_out[0].fps = fps_x_1000 / 1000;
			n_detector_dur_total = 0;
			n_landmark_dur_total = 0;
			n_cls_total = 0;	
			startTime = getTime();

			task_cnt ++;
		}

		if (task_cnt >= 10)
		{
			task_cnt = 0;
			vGetTaskCPUUsage();
		}
		if (vglite_inint_complete)
			send_req_to_dis_task(&uSendMSG);
	}
}

void send_res_to_eiq_task(dis_msg_strcut_t *msg)
{
	BaseType_t st;
	st = xQueueSend(eiqQueue, msg, 0);
	//PRINTF("\r\nvglite send %d:%d -- %d\r\n",msg->cmd,st,xTaskGetTickCount());
}
void eiq_task_init()
{
	eiqQueue = xQueueCreate(1, sizeof(dis_msg_strcut_t));

	if (xTaskCreate(eiq_task, "eiq_task", configMINIMAL_STACK_SIZE + 4000, NULL, 3, NULL) != pdPASS)
	{
		PRINTF("create eiq task error\r\n");
		while (1)
			;
	}
}

