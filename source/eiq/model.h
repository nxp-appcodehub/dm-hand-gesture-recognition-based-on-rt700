/*
 * Copyright 2020 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _MODEL_H_
#define _MODEL_H_

#include <stdint.h>

#include "fsl_common.h"

#if defined(__cplusplus)
extern "C" {
#endif /* __cplusplus */

/*******************************************************************************
 * Definitions
 ******************************************************************************/

#define MAX_TENSOR_DIMS 4

typedef struct
{
  uint32_t size;
  uint32_t data[MAX_TENSOR_DIMS];
} tensor_dims_t;

typedef enum
{
    kTensorType_FLOAT32 = 0,
    kTensorType_UINT8 = 1,
    kTensorType_INT8 = 2
} tensor_type_t;

typedef enum
{
    PALM_MODEL = 0,
    LANDMARK_MODEL = 1,
	EMBEDDER_MODEL = 2,
    CLASSIFIER_MODEL = 3,

    //CMD_RECOGNITION_MODEL = 3,
    MODEL_NUM
};




#define MAX_PALM_NUM 4
#define PALM_MODEL_INPUT_W 192
#define PALM_MODEL_INPUT_H 192
#define PALM_MODEL_INPUT_C 3


uint8_t* GetModelInputAddrByID(int idx,int *w, int *h, int *c);
uint8_t* GetModelOutputAddrByID(int idx);
uint8_t* MODEL_GetInputTensorDataByID(int idx,tensor_dims_t* dims, tensor_type_t* type);
uint8_t* MODEL_GetOutputTensorDataByID(int idx,tensor_dims_t* dims, tensor_type_t* type);
size_t Model_Get_Output_SizeByID(int idx);
status_t MODEL_RunInferenceByID(int idx);
status_t MODEL_Init_All();

#if defined(__cplusplus)
}
#endif /* __cplusplus */

#endif /* _MODEL_H_ */
