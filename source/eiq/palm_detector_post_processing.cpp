/*
 * Copyright 2022 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "stdlib.h"
#include "stdio.h"
#include "stdint.h"
#include "math.h"
#include "string.h"
#include "fsl_debug_console.h"
#include "tensorflow/lite/micro/kernels/micro_ops.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"
#include "model.h"
#include "palm_detector_post_processing.h"

typedef struct Anchor
{
    float x_center, y_center, w, h;
} Anchor;

static Anchor  s_anchors[2016];

typedef struct SsdAnchorsCalculatorOptions
{
    int input_size_width;
    int input_size_height;
    float anchor_offset_x;
    float anchor_offset_y;

    int num_layers;
    int* anchor_per_pixel;
    int* steps, steps_size;

    int* min_sizes;
    int* min_sizes_length_each;
    int min_sizes_cnt;

    int clip;

} SsdAnchorsCalculatorOptions;

int
GenerateAnchors(Anchor* anchors, const SsdAnchorsCalculatorOptions& options)
{
    int feature_maps[2][2];
    int* min_sizes = options.min_sizes;
    int* steps = options.steps;
    int clip = options.clip;
    int cnt = 0;

    for (int i = 0; i < options.steps_size; i++) {
        feature_maps[i][0] = ceilf(options.input_size_width / options.steps[i]);
        feature_maps[i][1] = ceilf(options.input_size_height / options.steps[i]);
    }

    for (int k = 0; k < options.steps_size; k++) {
        int* f = feature_maps[k];
        
        for (int i = 0; i < f[0]; i++) {
            for (int j = 0; j < f[1]; j++) {
                for (int min_size_cnt = 0; min_size_cnt < options.min_sizes_length_each[k]; min_size_cnt++) {
                    float s_kx = 1.0f * min_sizes[min_size_cnt] / options.input_size_width;
                    float s_ky = 1.0f * min_sizes[min_size_cnt] / options.input_size_height;

                    float cx = (j + 0.5) * options.steps[k] / options.input_size_width;
                    float cy = (i + 0.5) * options.steps[k] / options.input_size_height;
                    anchors[cnt].x_center = cx;
                    anchors[cnt].y_center = cy;
                    anchors[cnt].w = s_kx;
                    anchors[cnt++].h = s_ky;
                }
            }
        }
        min_sizes += options.min_sizes_length_each[k];
    }
    return 0;
}


int generate_ssd_anchors()
{
    // each strides has 2 anchor per piexel per aspect_ratios; the same strides will have extra * 2, that means for {16, 16, 16}, will have 2 * 3
    int strides[2] = { 8, 16 };
    int min_sizes_cnt = 2;
    int min_sizes_length_each[] = { 2, 6 };
    int min_sizes[] = { 8, 11, 14, 19, 26, 38, 64, 149 };

    SsdAnchorsCalculatorOptions anchor_options;
    anchor_options.input_size_height = 192;
    anchor_options.input_size_width = 192;
    anchor_options.anchor_offset_x = 0.5f;
    anchor_options.anchor_offset_y = 0.5f;

    anchor_options.steps = strides;
    anchor_options.steps_size = sizeof(strides) / sizeof(strides[0]);

    anchor_options.min_sizes = min_sizes;
    anchor_options.min_sizes_length_each = min_sizes_length_each;
    anchor_options.min_sizes_cnt = min_sizes_cnt;


    anchor_options.clip = 1;

    int anchor_size = 0;
    for (int i = 0; i < anchor_options.min_sizes_cnt; i++)
    {
        int feature_map_0 = anchor_options.input_size_width / anchor_options.steps[i];
        int feature_map_1 = anchor_options.input_size_height / anchor_options.steps[i];
        anchor_size += anchor_options.min_sizes_length_each[i] * feature_map_0 * feature_map_1;
    }

    //s_anchors = (Anchor*)malloc(sizeof(Anchor) * anchor_size);
    GenerateAnchors(s_anchors, anchor_options);

#if 0
    for (int i = 0; i < (int)anchor_size; i++)
    {
        fprintf(stderr, "[%4d](%f, %f, %f, %f)\n", i,
            s_anchors[i].x_center, s_anchors[i].y_center, s_anchors[i].w, s_anchors[i].h);
    }
#endif

    return 0;
}

#define M_PI (3.1415926)
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))

#define VAR_0 (0.1f)
#define VAR_1 (0.2f)
extern TfLiteTensor* MODEL_GetOutputTensorByID(int model_idx,uint32_t idx);


/* -------------------------------------------------- *
 *  Decode palm detection result
 *  Zero Copy
 * -------------------------------------------------- */
int decode_keypoints(palm_t *raw_boxes, float *raw_scores, int img_w, int img_h)
{
     float* scores_ptr = (float*)raw_scores;
     float* points_ptr = (float*)raw_boxes;

     int invalid_box_num = 0;

     TfLiteTensor* box_out, *score_out;
	 int8_t *box_addr, *score_addr;
	 float box_scale,score_scale;
	 int box_zero_point, score_zero_point;
	 box_out = MODEL_GetOutputTensorByID(PALM_MODEL,0);
	 score_out = MODEL_GetOutputTensorByID(PALM_MODEL,1);

	 box_scale = 	(static_cast<TfLiteAffineQuantization*>(box_out->quantization.params))->scale->data[0];
	 box_zero_point = (static_cast<TfLiteAffineQuantization*>(box_out->quantization.params))->zero_point->data[0];
	 box_addr = box_out->data.int8;

	 score_scale = 	(static_cast<TfLiteAffineQuantization*>(score_out->quantization.params))->scale->data[0];
	 score_zero_point = (static_cast<TfLiteAffineQuantization*>(score_out->quantization.params))->zero_point->data[0];
	 score_addr = score_out->data.int8;

     for (int i=0; i<MODEL_OUTPUS; i++)
     {
         palm_t* palm_item;
         Anchor anchor = s_anchors[i];
         float score;
         //float score0 = scores_ptr[i];
         //float score = 1.0f / (1.0f + exp(-score0));

         score = (static_cast<float>(score_addr[i] - score_zero_point) * score_scale);
         if (score <= PALM_SCORE_THRES)
        	 continue;

         palm_item = &raw_boxes[invalid_box_num];
         raw_scores[invalid_box_num] = score;


		 float* p = points_ptr + (i * 18);

		 for (int j=0;j<18;j++)
		 {
			 p[j] = (static_cast<float>(box_addr[i * 18 + j] - box_zero_point) * box_scale);
		 }

        /* boundary box */
        float sx = p[0];
        float sy = p[1];
        float w = p[2];
        float h = p[3];

        float cx = sx * VAR_0 * anchor.w + anchor.x_center;
        float cy = sy * VAR_0 * anchor.h + anchor.y_center;
        w = expf(w * VAR_1) * anchor.w;
        h = expf(h * VAR_1) * anchor.h;

        rect_t decoded_box;

#if 1
        decoded_box.x1 = (cx - w * 0.5f)*img_w;
		decoded_box.y1 = (cy - h * 0.5f)*img_h;
		decoded_box.x2 = (cx + w * 0.5f)*img_w;
		decoded_box.y2 = (cy + h * 0.5f)*img_h;
#else
        decoded_box.y1 = (cx - w * 0.5f)*img_w;
        decoded_box.x1 = (cy - h * 0.5f)*img_h;
        decoded_box.y2 = (cx + w * 0.5f)*img_w;
        decoded_box.x2 = (cy + h * 0.5f)*img_h;
#endif
        palm_item->rect = decoded_box;

        /* landmark positions (7 keys) */
        for (int j = 0; j < 7; j++)
        {
            float lx = p[4 + (2 * j) + 0];
            float ly = p[4 + (2 * j) + 1];
            lx = lx * VAR_0 * anchor.w + anchor.x_center;
            ly = ly * VAR_0 * anchor.h + anchor.y_center;

            palm_item->keys[j][0] = lx*img_w;
            palm_item->keys[j][1] = ly*img_h;
        }

        invalid_box_num ++;

     }
     return invalid_box_num;
 }



 /* -------------------------------------------------- *
  *  Apply NonMaxSuppression:
  * -------------------------------------------------- */
 static float
     calc_intersection_over_union(rect_t& rect0, rect_t& rect1)
 {
     float sx0 = rect0.x1;
     float sy0 = rect0.y1;
     float ex0 = rect0.x2;
     float ey0 = rect0.y2;
     float sx1 = rect1.x1;
     float sy1 = rect1.y1;
     float ex1 = rect1.x2;
     float ey1 = rect1.y2;

     float xmin0 = MIN(sx0, ex0);
     float ymin0 = MIN(sy0, ey0);
     float xmax0 = MAX(sx0, ex0);
     float ymax0 = MAX(sy0, ey0);
     float xmin1 = MIN(sx1, ex1);
     float ymin1 = MIN(sy1, ey1);
     float xmax1 = MAX(sx1, ex1);
     float ymax1 = MAX(sy1, ey1);

     float area0 = (ymax0 - ymin0) * (xmax0 - xmin0);
     float area1 = (ymax1 - ymin1) * (xmax1 - xmin1);
     if (area0 <= 0 || area1 <= 0)
         return 0.0f;

     float intersect_xmin = MAX(xmin0, xmin1);
     float intersect_ymin = MAX(ymin0, ymin1);
     float intersect_xmax = MIN(xmax0, xmax1);
     float intersect_ymax = MIN(ymax0, ymax1);

     float intersect_area = MAX(intersect_ymax - intersect_ymin, 0.0f) *
         MAX(intersect_xmax - intersect_xmin, 0.0f);

     return intersect_area / (area0 + area1 - intersect_area);
 }

int
     non_max_suppression(palm_t raw_boxes[MODEL_OUTPUS], float raw_scores[MODEL_OUTPUS], int invalid_box_num, float iou_thresh, palm_result_t palm_result[MAX_PALMS])
 {
     int candinates = 0;
     for (; candinates < MAX_PALMS; candinates++)
     {
        float max_scores = 0.0f;
        int max_indice = 0;
        // find the maximum first
        for (int i = 0; i < invalid_box_num; i++)
        {
            if (raw_scores[i] > max_scores)
            {
                max_scores = raw_scores[i];
                max_indice = i;
            }
        }
        // the maximum score did not reach the thr, break

        // we have found the max, caculate the weighted NMS
        float keypoints[KEY_POINTS * 2] = {0.0f};
        float w_xmin = 0.0f;
        float w_ymin = 0.0f;
        float w_xmax = 0.0f;
        float w_ymax = 0.0f;
        float total_score = 0.0f;
        int total_overlap = 0;
        palm_t hand_condidate = raw_boxes[max_indice];

        for (int i = 0; i < invalid_box_num; i++)
        {
            float scores = raw_scores[i];

            palm_t hand_tmp = raw_boxes[i];
            float iou = calc_intersection_over_union(hand_condidate.rect, hand_tmp.rect);
            if (iou >= iou_thresh)
            {
                // no chance to be the second bigger box
                raw_scores[i] = 0;
                w_xmin += hand_tmp.rect.x1 * scores;
                w_ymin += hand_tmp.rect.y1 * scores;
                w_xmax += hand_tmp.rect.x2 * scores;
                w_ymax += hand_tmp.rect.y2 * scores;

                total_score += scores;

                // handle the keypoints
                for (int j = 0; j < KEY_POINTS; j++)
                {
                    keypoints[j * 2] += (hand_tmp.keys[j][0]) * scores;
                    keypoints[j * 2 + 1] += (hand_tmp.keys[j][1]) * scores;
                }
                total_overlap += 1;
            }
        }
        // average the results, and assign
        palm_result[candinates].palm.rect.x1 = w_xmin / total_score;
        palm_result[candinates].palm.rect.y1 = w_ymin / total_score;
        palm_result[candinates].palm.rect.x2 = w_xmax / total_score;
        palm_result[candinates].palm.rect.y2 = w_ymax / total_score;

        for (int i = 0; i < KEY_POINTS; i++)
        {
            palm_result[candinates].palm.keys[i][0] = keypoints[i * 2 + 0] / total_score;
            palm_result[candinates].palm.keys[i][1] = keypoints[i * 2 + 1] / total_score;
        }

        palm_result[candinates].score = total_score / total_overlap;
     }

     return candinates;
 }

 /* -------------------------------------------------- *
  *  Got Rotation angle:
  * -------------------------------------------------- */
 static void
     compute_rotation(palm_result_t& palm_result)
 {
     float x0 = palm_result.palm.keys[0][0];  // Center of wrist.
     float y0 = palm_result.palm.keys[0][1];
     float x1 = palm_result.palm.keys[4][0];  // MCP of middle finger.
     float y1 = palm_result.palm.keys[4][1];


     float theta = atan2f((y1 - y0), (x1 - x0));
     float angle_y = fabsf(theta);

     angle_y = 90.0f - (angle_y * (180.f/M_PI));

     if( angle_y < 0.0f )
    	 angle_y = fabsf(angle_y);
     else
	 	 palm_result.rotation = 0 - angle_y;

    if (fabsf(angle_y) < 45)
        palm_result.rotation = 0;
    else
        palm_result.rotation = angle_y;
 }

// caculate the area and rotated angle
 void get_area_croped(palm_result_t palm_result[MAX_PALMS], float scale, float offset_x, float offset_y
    , int img_w, int img_h,int model_w, int model_h)
 {
     for (int i = 0; i < MAX_PALMS; i++)
     {
        if (palm_result[i].score <= PALM_SCORE_THRES)
            continue;

         compute_rotation(palm_result[i]);
         float x1 = palm_result[i].palm.rect.x1;
         float y1 = palm_result[i].palm.rect.y1;
         float x2 = palm_result[i].palm.rect.x2;
         float y2 = palm_result[i].palm.rect.y2;
         float w = (x2 - x1), h = (y2 - y1);

         //PRINTF("Ori rect %f,%f,%f,%f\r\n",x1,y1,x2,y2);

         int new_w = MIN((int)(w * scale), model_w);
         int new_h = MIN((int)(h * scale), model_h);

         float angle = palm_result[i].rotation;
         if ((angle > 45.0f) && (angle < 135.0f))
         {
        	 offset_x = -0.6;
        	 offset_y = 0;
         }
         else if ((angle < -45.0f ) && (angle > -135.0f))
         {
        	 offset_x = 0.6;
        	 offset_y = 0;
         }
         else
         {
        	 offset_x = 0;
        	 offset_y = -0.6;
         }

         int x_begin = MAX(x1 + int(offset_x * w) - (new_w - w) / 2.0f, 0);
         int y_begin = MAX(y1 + int(offset_y * h) - (new_h - h) / 2.0f, 0);

         palm_result[i].palm.rect.x1 = (x_begin);
         palm_result[i].palm.rect.y1 = (y_begin);
         palm_result[i].palm.rect.x2 = MIN(((x_begin + new_w)),model_w);
         palm_result[i].palm.rect.y2 = MIN(((y_begin + new_h)),model_h);


#if 0
         PRINTF("rect:%f,%f,%f,%f angle:%f score:%f \r\nkps: ",
             palm_result[i].palm.rect.x1, palm_result[i].palm.rect.y1,
             palm_result[i].palm.rect.x2, palm_result[i].palm.rect.y2,
             palm_result[i].rotation,palm_result[i].score);
         for (int j=0;j<7;j++)
        	 PRINTF("(%f, %f) ",palm_result[i].palm.keys[j][0],palm_result[i].palm.keys[j][1]);
         PRINTF("\r\n\r\n");
#endif
     }
 }

void printMatrix(float matrix[3][3]) {
    int N = 3;
     for (int i = 0; i < N; i++) {
         for (int j = 0; j < N; j++) {
             printf("%.2f\t", matrix[i][j]);
         }
     }
     printf("\n");
 }

 void swapRows(float matrix[3][3 * 2], int row1, int row2) {
     int N = 3;
     for (int j = 0; j < N * 2; j++) {
         float temp = matrix[row1][j];
         matrix[row1][j] = matrix[row2][j];
         matrix[row2][j] = temp;
     }
 }

 int inverseMatrix(float matrix[3][3], float inverse[3][3]) {
     int N = 3;
     float augmented[3][3 * 2];
     float temp;

     for (int i = 0; i < N; i++) {
         for (int j = 0; j < N; j++) {
             augmented[i][j] = matrix[i][j];
         }
         for (int j = N; j < N * 2; j++) {
             augmented[i][j] = (i == j - N) ? 1.0f : 0.0f;
         }
     }

     for (int i = 0; i < N; i++) {
         if (fabs(augmented[i][i]) < 1e-6) {
             int swapRow = -1;
             for (int k = i + 1; k < N; k++) {
                 if (fabs(augmented[k][i]) > 1e-6) {
                     swapRow = k;
                     break;
                 }
             }

             if (swapRow == -1) {
                 return -1; 
             }

             swapRows(augmented, i, swapRow);
         }

         temp = augmented[i][i];
         for (int j = 0; j < N * 2; j++) {
             augmented[i][j] /= temp;
         }

         for (int k = 0; k < N; k++) {
             if (k != i && fabs(augmented[k][i]) > 1e-6) {
                 temp = augmented[k][i];
                 for (int j = 0; j < N * 2; j++) {
                     augmented[k][j] -= augmented[i][j] * temp;
                 }
             }
         }
     }

     for (int i = 0; i < N; i++) {
         for (int j = 0; j < N; j++) {
             inverse[i][j] = augmented[i][j + N];
         }
     }

     return 0;
 }

 // the w_h is the shape before fed to model, just after the rotated
 // raw : 256 * 256
 // rotated by muply matrix: 324 * 324 or directly 192 * 192, the w_h is 324
 // the model needs 192*192
 void matrix_dot(float matrix[3][3], float landmarks[21][3], int w_h)
 {
     // in-place copy
     for (int i = 0; i < 21; i++)
     {
         float x = landmarks[i][0];
         float y = landmarks[i][1];
         /*
         * a   b   c   x    
         * d   e   f . y => (a * x + b * y + c, d * x + e * y + f)
         * 0   0   1   0
         */
         landmarks[i][0] = (x * matrix[0][0] + y * matrix[0][1] + matrix[0][2]) * w_h;
         landmarks[i][1] = (x * matrix[1][0] + y * matrix[1][1] + matrix[1][2]) * w_h;
    }
}
