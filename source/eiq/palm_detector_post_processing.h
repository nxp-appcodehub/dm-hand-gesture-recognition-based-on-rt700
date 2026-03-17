/*
 * Copyright 2022 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef __PALM_POST_DETECTION_H__
#define __PALM_POST_DETECTION_H__

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_PALMS (1)
#define KEY_POINTS (7)
typedef struct rect
{
    float x1, y1, x2, y2;
} rect_t;

typedef struct palm
{
    rect_t rect;
    float keys[7][2]; // (x, y)
} palm_t;

typedef struct palm_result
{
    palm_t palm;
    float rotation;
    float score;
} palm_result_t;

#define MODEL_OUTPUS (2016)
#define BOXES_PER_PALM (18) // 4 for box, 14 for keypoints
#define PALM_SCORE_THRES 0.6

int generate_ssd_anchors();
int decode_keypoints(palm_t raw_boxes[MODEL_OUTPUS], float raw_scores[MODEL_OUTPUS], int img_w, int img_h);
int non_max_suppression(palm_t raw_boxes[MODEL_OUTPUS], float raw_scores[MODEL_OUTPUS], int invalid_box_num, float iou_thresh, palm_result_t palm_result[MAX_PALMS]);
void get_area_croped(palm_result_t palm_result[MAX_PALMS], float scale, float offset_x, float offset_y
    , int img_w, int img_h,int model_w, int model_h);
int inverseMatrix(float matrix[3][3], float inverse[3][3]);
void matrix_dot(float matrix[3][3], float landmarks[21][3]);

#ifdef __cplusplus
}
#endif

#endif // __PALM_POST_DETECTION_H__
