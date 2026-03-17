/*
 * Copyright 2022 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "tensorflow/lite/micro/kernels/micro_ops.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/kernels/neutron/neutron.h"

tflite::MicroOpResolver &MODEL_GetOpsResolver()
{
    static tflite::MicroMutableOpResolver<29> s_microOpResolver;

    s_microOpResolver.AddAveragePool2D();
	s_microOpResolver.AddConv2D();
	s_microOpResolver.AddDepthwiseConv2D();
	s_microOpResolver.AddDequantize();
	s_microOpResolver.AddReshape();
	s_microOpResolver.AddSoftmax();
	s_microOpResolver.AddPad();
	s_microOpResolver.AddPadV2();
	s_microOpResolver.AddConcatenation();
	s_microOpResolver.AddGather();
	s_microOpResolver.AddTranspose();
	s_microOpResolver.AddQuantize();
	s_microOpResolver.AddLogistic();
	s_microOpResolver.AddMaxPool2D();
	s_microOpResolver.AddResizeNearestNeighbor();
	s_microOpResolver.AddAdd();
	s_microOpResolver.AddPrelu();
	s_microOpResolver.AddMean();
	s_microOpResolver.AddFullyConnected();

	s_microOpResolver.AddSub();
	s_microOpResolver.AddUnpack();
	s_microOpResolver.AddReduceMax();
	s_microOpResolver.AddReduceMin();
	s_microOpResolver.AddMaximum();
	s_microOpResolver.AddDiv();
	s_microOpResolver.AddStridedSlice();
	s_microOpResolver.AddSoftmax();
	s_microOpResolver.AddMul();

	s_microOpResolver.AddCustom(tflite::GetString_NEUTRON_GRAPH(),
        tflite::Register_NEUTRON_GRAPH());


    return s_microOpResolver;
}
