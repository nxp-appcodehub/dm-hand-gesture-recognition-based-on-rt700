/*
 * Copyright (c) 2015-2016, Freescale Semiconductor, Inc.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 * o Redistributions of source code must retain the above copyright notice, this list
 *   of conditions and the following disclaimer.
 *
 * o Redistributions in binary form must reproduce the above copyright notice, this
 *   list of conditions and the following disclaimer in the documentation and/or
 *   other materials provided with the distribution.
 *
 * o Neither the name of Freescale Semiconductor, Inc. nor the names of its
 *   contributors may be used to endorse or promote products derived from this
 *   software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
	
	
	.section .data.$NCACHE_REGION
	.align 8
	.global landmark_model_data
	.global landmark_model_data_end
	.global palm_model_data
	.global palm_model_data_end

	.global guesture_cls_model_data
	.global guesture_cls_model_data_end
	.global guesture_embedder_model_data
	.global guesture_embedder_model_data_end


landmark_model_data:
	.incbin "../source/eiq/hand_landmark_quant_int8_converted.tflite"
landmark_model_data_end:

.align 8
palm_model_data:
	.incbin "../source/eiq/blaze_detector_ptq_int8_converted.tflite"
palm_model_data_end:

.align 8
guesture_cls_model_data:
	.incbin "../source/eiq/canned_gesture_classifier_i8_opt.tflite"
guesture_cls_model_data_end:

.align 8
guesture_embedder_model_data:
	.incbin "../source/eiq/gesture_embedder1_i8_opt.tflite"
guesture_embedder_model_data_end:


