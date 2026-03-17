/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "fsl_debug_console.h"
#include "tensorflow/lite/micro/kernels/micro_ops.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "hand_landmark_output.h"
#include "model.h"

extern TfLiteTensor* MODEL_GetOutputTensorByID(int model_idx,uint32_t idx);
extern size_t Model_Get_Output_SizeByID(int idx);
static float out_scales[4] = {0.003906,0.000779,0.003906,1.244093};
static int out_zeropoints[4] = {-128,-11,-128,-69};
static int8_t *out_int8_addr[4] = {0};
void hand_landmark_init() 
{
    int out_len = Model_Get_Output_SizeByID(LANDMARK_MODEL);
    TfLiteTensor* model_output;


    for (int i = 0; i < out_len; i++)
    {
        model_output = MODEL_GetOutputTensorByID(LANDMARK_MODEL,i);

       out_scales[i] = 	(static_cast<TfLiteAffineQuantization*>(model_output->quantization.params))->scale->data[0];
        out_zeropoints[i] = (static_cast<TfLiteAffineQuantization*>(model_output->quantization.params))->zero_point->data[0];
        out_int8_addr[i] = model_output->data.int8;

        PRINTF("out %d size=%d addr=0x%x, scale=%f, zero=%d\r\n",i,model_output->bytes,out_int8_addr[i],out_scales[i],out_zeropoints[i]);
    }
}

void hand_landmark_deocde(hand_landmark_output_t *output)
{
    int zero_point;
    float scale;
    TfLiteTensor* model_output;
    if (output == NULL)
        return;

        
    output->has_hand = (static_cast<float>(out_int8_addr[HAND_LANDMARK_HAS_HAND][0]  - out_zeropoints[HAND_LANDMARK_HAS_HAND]) * out_scales[HAND_LANDMARK_HAS_HAND]);
    output->left_hand = (static_cast<float>(out_int8_addr[HAND_LANDMARK_LEFT_HAND][0] - out_zeropoints[HAND_LANDMARK_LEFT_HAND])* out_scales[HAND_LANDMARK_LEFT_HAND]);


    //PRINTF("%f:%f\r\n",output->has_hand,output->left_hand );
	for (int i=0;i<KP_NUM;i++)
	{
		output->global_keypoints[i][0] = (int16_t)(static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);
		output->global_keypoints[i][1] = (int16_t)(static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3+1] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);
		output->global_keypoints[i][2] = (int16_t)(static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3+2] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);



		output->f_global_keypoints[i][0] = (static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);
		output->f_global_keypoints[i][1] = (static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3+1] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);
		output->f_global_keypoints[i][2] = (static_cast<float>(out_int8_addr[HAND_LANDMARK_GLOBAL_KP][i*3+2] - out_zeropoints[HAND_LANDMARK_GLOBAL_KP]) * out_scales[HAND_LANDMARK_GLOBAL_KP]);

		//PRINTF("%f,%f,%f\r\n",output->relative_keypoints[i][0],output->relative_keypoints[i][1],output->relative_keypoints[i][2]);
	}
    
	//PRINTF("\r\n");


    return;
}
