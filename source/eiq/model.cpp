/* Copyright 2019 The TensorFlow Authors. All Rights Reserved.
#include <eiq/model.h>
#include <eiq/model_data.h>
   Copyright 2021-2023 NXP

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
==============================================================================*/

/* File modified by NXP. Changes are described in file
   /middleware/eiq/tensorflow-lite/readme.txt in section "Release notes" */

#include "tensorflow/lite/micro/kernels/micro_ops.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"
#include "tensorflow/lite/micro/micro_profiler.h"
#include "tensorflow/lite/micro/recording_micro_allocator.h"
#include "fsl_debug_console.h"
#include "model.h"


#define MODEL_NAME "yolox_nano"
#define MODEL_INPUT_MEAN 127.5f
#define MODEL_INPUT_STD 127.5f


extern tflite::MicroOpResolver &MODEL_GetOpsResolver();
constexpr int kTensorArenaSize = 1200 * 1024;
// An area of memory to use for input, output, and intermediate arrays.
// (Can be adjusted based on the model needs.)
#ifdef TENSORARENA_NONCACHE
static uint8_t s_tensorArena[1][kTensorArenaSize] __ALIGNED(16) __attribute__((section("NonCacheable")));

#else
static uint8_t s_tensorArena[kTensorArenaSize] __ALIGNED(16);

#endif

extern char palm_model_data[];
extern char landmark_model_data[];
extern char guesture_embedder_model_data[];
extern char guesture_cls_model_data[];
char *modles_data[MODEL_NUM] = {
    palm_model_data,
    landmark_model_data,
	guesture_embedder_model_data,
	guesture_cls_model_data
};



static const char *modles_name[MODEL_NUM] = {
    "palm_detect",
    "hand landmark",
	"embedder",
    "classifier",
};

static tflite::MicroInterpreter* s_interpreters[MODEL_NUM] = {0};
static tflite::MicroOpResolver *s_op_resolver = {nullptr};

status_t MODEL_Init_All()
{
    const tflite::Model* s_model = nullptr;
    uint32_t tensorarena_model_off = sizeof(tflite::MicroInterpreter) * MODEL_NUM;
    uint32_t tensorarena_size = kTensorArenaSize - tensorarena_model_off;
    uint32_t max_non_persistent_buffer_size = 0;
	uint32_t total_persistent_buffer_usage = 0;

    for(int i=0;i<MODEL_NUM;i++)
    {
        PRINTF("Model%d Initialization stage: \r\n", i);
		// Map the model into a usable data structure. This doesn't involve any
		// copying or parsing, it's a very lightweight operation.
		s_model = tflite::GetModel(modles_data[i]);
		if (s_model->version() != TFLITE_SCHEMA_VERSION)
		{
			PRINTF("Model provided is schema version %d not equal "
				   "to supported version %d.",
				   s_model->version(), TFLITE_SCHEMA_VERSION);
			return kStatus_Fail;
		}
		if (s_op_resolver == nullptr)
		{
			tflite::MicroOpResolver &micro_op_resolver = MODEL_GetOpsResolver();
			s_op_resolver = &micro_op_resolver;
		}
        tflite::RecordingMicroAllocator*allocator = tflite::RecordingMicroAllocator::Create(s_tensorArena[0] + tensorarena_model_off, tensorarena_size);
		tflite::MicroInterpreter *static_interpreter = new(s_tensorArena[0] + i * sizeof(tflite::MicroInterpreter)) tflite::MicroInterpreter(
			s_model, *s_op_resolver, allocator);//s_tensorArena[0] + tensorarena_model_off, kTensorArenaSize - tensorarena_model_off);
            s_interpreters[i] = static_interpreter;

        TfLiteStatus allocate_status = s_interpreters[i]->AllocateTensors();
		if (allocate_status != kTfLiteOk)
		{
			PRINTF("AllocateTensors() failed\r\n");
			return kStatus_Fail;
		}

		size_t persistent_buffer_used = allocator->GetSimpleMemoryAllocator()->GetPersistentUsedBytes();
		size_t non_persistent_buffer_used = allocator->GetSimpleMemoryAllocator()->GetNonPersistentUsedBytes();

		tensorarena_size -= persistent_buffer_used;

		if(non_persistent_buffer_used > max_non_persistent_buffer_size)
		{
			max_non_persistent_buffer_size = non_persistent_buffer_used;
		}

		if(max_non_persistent_buffer_size > tensorarena_size)
		{
			PRINTF("AllocateTensors() failed, extra %d memory needed\r\n", (max_non_persistent_buffer_size - tensorarena_size));
			return kStatus_Fail;
		}

		total_persistent_buffer_usage += persistent_buffer_used;
		allocator->PrintAllocations();
    }

    PRINTF("Total Tensorarena usage: %d B \r\n", total_persistent_buffer_usage + max_non_persistent_buffer_size + tensorarena_model_off);
	return kStatus_Success;
}

status_t MODEL_RunInferenceByID(int idx)
{
    if (s_interpreters[idx]->Invoke() != kTfLiteOk)
    {
        PRINTF("%s Invoke failed!\r\n",modles_name[idx]);
        return kStatus_Fail;
    }

    return kStatus_Success;
}

uint8_t* GetModelInputAddrByID(int idx,int *w, int *h, int *c)
{

	tensor_dims_t inputDims;
	tensor_type_t inputType;

	uint8_t* inputData = MODEL_GetInputTensorDataByID(idx,&inputDims, &inputType);

	*h = inputDims.data[1];
	*w = inputDims.data[2];
	*c = inputDims.data[3];

	return inputData;
}


uint8_t* GetModelOutputAddrByID(int idx)
{

	tensor_dims_t outputDims;
	tensor_type_t outputType;

	uint8_t* outputData = MODEL_GetOutputTensorDataByID(idx,&outputDims, &outputType);



	return outputData;
}

uint8_t* GetTensorData(TfLiteTensor* tensor, tensor_dims_t* dims, tensor_type_t* type)
{
    switch (tensor->type)
    {
        case kTfLiteFloat32:
            *type = kTensorType_FLOAT32;
            break;
        case kTfLiteUInt8:
            *type = kTensorType_UINT8;
            break;
        case kTfLiteInt8:
            *type = kTensorType_INT8;
            break;
        default:
            assert("Unknown input tensor data type");
    };

    dims->size = tensor->dims->size;
    assert(dims->size <= MAX_TENSOR_DIMS);
    for (int i = 0; i < tensor->dims->size; i++)
    {
        dims->data[i] = tensor->dims->data[i];
    }

    return tensor->data.uint8;
}

uint8_t* MODEL_GetInputTensorDataByID(int idx,tensor_dims_t* dims, tensor_type_t* type)
{
    TfLiteTensor* inputTensor = s_interpreters[idx]->input(0);

    return GetTensorData(inputTensor, dims, type);
}

uint8_t* MODEL_GetOutputTensorDataByID(int idx,tensor_dims_t* dims, tensor_type_t* type)
{
    TfLiteTensor* outputTensor = s_interpreters[idx]->output(0);

    return GetTensorData(outputTensor, dims, type);
}

size_t Model_Get_Output_SizeByID(int idx)
{
  return s_interpreters[idx]->outputs_size();
}

TfLiteTensor* MODEL_GetOutputTensorByID(int model_idx,uint32_t idx)
{
    return s_interpreters[model_idx]->output(idx);
}
