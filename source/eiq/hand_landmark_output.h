/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _HAND_LANDMASK_OUTPUT_H_
#define _HAND_LANDMASK_OUTPUT_H_
#if defined(__cplusplus)
extern "C" {
#endif /* __cplusplus */

typedef struct hand_landmark_output
{
    float has_hand;
    float left_hand;
    int gesture_type;
    int hand_valid;
    int fps;
	int16_t global_keypoints[21][3];
    float f_global_keypoints[21][3];
} hand_landmark_output_t;

#define HAND_LANDMARK_HAS_HAND 2
#define HAND_LANDMARK_LEFT_HAND 0
#define HAND_LANDMARK_GLOBAL_KP 3
#define HAND_LANDMARK_RELATIVE_KP 1

#define KP_NUM 21
#define HAS_HAND_THRESHOLD 0.6f
#define LEFT_HAND_THRESHOLD 0.5f


void hand_landmark_init(void);
void hand_landmark_deocde(hand_landmark_output_t *output);

#if defined(__cplusplus)
}
#endif /* __cplusplus */

#endif
