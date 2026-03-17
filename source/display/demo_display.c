/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include "fsl_debug_console.h"
#include "pin_mux.h"
#include "clock_config.h"

#include "vglite_support.h"
#include "vglite_window.h"
/*-----------------------------------------------------------*/
#include "vg_lite.h"
#include "vg_lite_text.h"
#include "freesans.h"
#include "fsl_jpegdec.h"

#include "fsl_gpio.h"
#include "display_support.h"
#include "demo_display.h"
#include "lowlatencyblockpool.h"
#include "timers.h"
#include "eiq_app.h"

#include "labels.h"
/*******************************************************************************
 * Definitions
 ******************************************************************************/




#if (CUSTOM_VGLITE_MEMORY_CONFIG != 1)
#error "Application must be compiled with CUSTOM_VGLITE_MEMORY_CONFIG=1"
#else
#define VGLITE_COMMAND_BUFFER_SZ (128 * 1024)
/* On RT595S */
#if defined(CPU_MIMXRT595SFFOC_cm33) || defined(CPU_MIMXRT798SGFOA_cm33_core0)
#define VGLITE_HEAP_SZ 0x100000 /* 1 MB */
/* On RT1170 */
#elif defined(CPU_MIMXRT1176DVMAA_cm7) || defined(CPU_MIMXRT1166DVM6A_cm7)
#define VGLITE_HEAP_SZ 8912896 /* 8.5 MB */
#else
#error "Unsupported CPU !"
#endif
#if (720 * 1280 == (DEMO_PANEL_WIDTH) * (DEMO_PANEL_HEIGHT))
#define TW 720
/* On RT595S */
#if defined(CPU_MIMXRT595SFFOC_cm33)
/* Tessellation window = 720 x 128 */
#define TH 128
/* On RT798S */
#elif defined(CPU_MIMXRT798SGFOA_cm33_core0)
/* Tessellation window = 720 x 640 */
#define TH 640
/* On RT1170 */
#elif defined(CPU_MIMXRT1176DVMAA_cm7) || defined(CPU_MIMXRT1166DVM6A_cm7)
/* Tessellation window = 720 x 1280 */
#define TH 1280
#else
#error "Unsupported CPU !"
#endif
/* Panel RM67162. Supported only by platform RT595S. */
#elif (400 * 400 == (DEMO_PANEL_WIDTH) * (DEMO_PANEL_HEIGHT))
/* Tessellation window = 400 x 400 */
#define TW 400
#define TH 256
#else
/* Tessellation window = 256 x 256 */
#define TW 256
#define TH 256
#endif

#define DBG_LINE_LOG	//PRINTF(" %d \r\n",__LINE__)

/* Allocate the heap and set the command buffer(s) size */
AT_NONCACHEABLE_SECTION_ALIGN(uint8_t vglite_heap[VGLITE_HEAP_SZ], 64);

void *vglite_heap_base        = &vglite_heap;
uint32_t vglite_heap_size     = VGLITE_HEAP_SZ;
#endif


#define VG_LITE_ALIGN(number, alignment)    \
        (((number) + ((alignment) - 1)) & ~((alignment) - 1))


AT_NONCACHEABLE_SECTION_ALIGN(static jpegdec_descpt_t s_decoderDespt[2],64);

#include "fsl_jpegdec.h"

JPEG_DECODER_Type g_jpegdec = {
    .core    = JPEGDEC,
    .wrapper = JPGDECWRP,
};


#define APP_JPEGDEC            (&g_jpegdec)
#define APP_JPEGDEC_IRQHandler JPEGDEC_IRQHandler
#define APP_JPEGDEC_IRQn       JPEGDEC_IRQn

#define IMAGE_FROM_CAMERA 1
#define JPG_DECODE_TO_PSRAM  1
/*******************************************************************************
 * Variables
 ******************************************************************************/
static vg_lite_display_t display;
static vg_lite_window_t window;


static vg_lite_matrix_t matrix;
volatile bool s_frameDone = false;


uint8_t usbbuff[2][200*1024] __attribute__((aligned(64)));
#if JPG_DECODE_TO_PSRAM
uint8_t * s_decode_buf[3] = {
		(uint8_t *) 0x60400000U,
		(uint8_t *) 0x60500000U,
        (uint8_t *) 0x60600000U
};
#else
uint8_t s_decode_buf[2][JPG_WIDTH*JPG_HEIGHT*2] __attribute__((aligned(64)))  __attribute__((section("NonCacheable.dat")));
#endif


AT_NONCACHEABLE_SECTION_ALIGN(uint8_t palm_model_buffer[PALM_MODEL_IN_W*PALM_MODEL_IN_H*3],64);
AT_NONCACHEABLE_SECTION_ALIGN(uint8_t landmark_model_buffer[LANDMARK_MODEL_IN_W*LANDMARK_MODEL_IN_H*3],64);
AT_NONCACHEABLE_SECTION_ALIGN(uint8_t s_jpg_buffer[JPEG_POOL_ITEMS][JPG_CNT*JPG_SIZE + LLBP_HEADER_SIZE],16);
static LLBP_Handle_t s_jpg_pool[JPEG_POOL_ITEMS];



QueueHandle_t disQueue;
SemaphoreHandle_t jpgISRMutex;
TimerHandle_t redrawTimer;
static uint32_t preview_buffer_addr = 0;

static vg_lite_font_params_t font_params = {
    .font_type      = eFontTypeVector,
    .font_weight    = eFontWeightRegular,
    .font_stretch   = eFontStretchNormal,
    .font_style     = eFontStyleNormal,
    .font_height    = 35
};
static vg_lite_font_attributes_t font_attribs = {
    .justify        = 0,
    .alignment      = eTextAlignLeft,
    .width          = 1200,
    .height         = 50,
    .text_color     = OPAQUE_VGLITE_COLOUR(0, 0, 0), /* black */
    .bg_color       = OPAQUE_VGLITE_COLOUR(0xff, 0xff, 0xff), /* white */
    .tspan_has_dx_dy = 0,
    .margin         = 5,
    .anchor         = 0,
    .scale          = 1,
    .font_height    = 34,
    .last_x         = 0,
    .last_y         = 0,
    .last_dx        = 0
};

static vg_lite_font_attributes_t title_attribs = {
    .justify        = 0,
    .alignment      = eTextAlignLeft,
    .width          = 1200,
    .height         = 50,
    .text_color     = OPAQUE_VGLITE_COLOUR(0, 0, 0), /* black */
    .bg_color       = OPAQUE_VGLITE_COLOUR(0xff, 0xff, 0xff), /* white */
    .tspan_has_dx_dy = 0,
    .margin         = 5,
    .anchor         = 0,
    .scale          = 1,
    .font_height    = 50,
    .last_x         = 0,
    .last_y         = 0,
    .last_dx        = 0
};

static vg_lite_font_t font = VG_LITE_INVALID_FONT;

extern unsigned char freesans_vft[];

#if (USE_BUFFER_COMPRESSION == 1)
static vg_lite_compression_info_t c_info;
#endif
/*******************************************************************************
 * Prototypes
 ******************************************************************************/
int init_buffer(vg_lite_buffer_t * buffer, vg_lite_buffer_format_t fmt, int width,int height, int stride, uint8_t *mem_source);
uint32_t jpg_decode(uint8_t *jpg_src_buff, uint32_t jpg_src_buff_size,uint32_t *jpg_width, uint32_t *jpg_height);
uint32_t getTime();
void cam_pruduce_jpg(uint8_t idx, uint8_t *pBuf, uint32_t size, uint8_t format)
{
	if (format != IMG_FORMAT_JPG)
	{
		PRINTF("PI unsupported format fmt:%d\r\n", format);
		return;
	}

	if (size > JPG_SIZE)
	{
		PRINTF("Jpeg size (%d) bigger than max (%d), drop it\r\n",size, JPG_SIZE);
		return;
	}
	LLBP_Produce(s_jpg_pool[0], idx, size, (const char* )pBuf);
	LLBP_Produce(s_jpg_pool[1], idx, size, (const char* )pBuf);
}

void preview_decode(char *pBuf, uint32_t imagesize)
{
	uint32_t  jpg_width, jpg_height;
	preview_buffer_addr = jpg_decode((uint8_t *)pBuf, imagesize,  &jpg_width, &jpg_height);
}

int get_latest_jpg(uint8_t idx, pfnConsume_t consume_func)
{
	return LLBP_Consume(s_jpg_pool[idx], 0, 0, NULL,consume_func);
}

void demo_display_buffer_list_init()
{
	for (int i=0;i<JPEG_POOL_ITEMS;i++)
	{
		s_jpg_pool[i] = LLBP_Create(1,
								1,
								0,
								 JPG_SIZE,
								 (char* )(s_jpg_buffer[i] + 5), sizeof(JPG_CNT*JPG_SIZE + LLBP_HEADER_SIZE) - 5);

		if (s_jpg_pool[i] == NULL)
		{
			PRINTF("JPG Pool Init failed\\r\n");
			while(1);
		}
	}

}

static void cleanup(void)
{

}

static vg_lite_error_t init_vg_lite(void)
{
    vg_lite_error_t error = VG_LITE_SUCCESS;
    int fb_width, fb_height;

    error = VGLITE_CreateDisplay(&display);
    if (error)
    {
        PRINTF("VGLITE_CreateDisplay failed: VGLITE_CreateDisplay() returned error %d\r\n", error);
        return error;
    }

#if (USE_BUFFER_COMPRESSION == 1)
    error = VGLITE_SetCompressionInfo(&c_info);
    if (error)
    {
        PRINTF("VGLITE_SetCompressionInfo failed: VGLITE_SetCompressionInfo() returned error %d\r\n", error);
        cleanup();
        return error;
    }
    error = VGLITE_CreateWindow(&display, &window, &c_info);
#else
    error = VGLITE_CreateWindow(&display, &window, NULL);
#endif

    if (error)
    {
        PRINTF("VGLITE_CreateWindow failed: VGLITE_CreateWindow() returned error %d\r\n", error);
        return error;
    }
    // Set GPU command buffer size for this drawing task.
    error = vg_lite_set_command_buffer_size(VGLITE_COMMAND_BUFFER_SZ);
    if (error)
    {
        PRINTF("vg_lite_set_command_buffer_size() returned error %d\n", error);
        cleanup();
        return error;
    }
    // Initialize the draw.
    error = vg_lite_init(TW, TH);
    if (error)
    {
        PRINTF("vg_lite engine init failed: vg_lite_init() returned error %d\r\n", error);
        cleanup();
        return error;
    }

    // Setup a scale at center of buffer.
    fb_width  = window.width;
    fb_height = window.height;
    vg_lite_identity(&matrix);
    vg_lite_translate(fb_width / 2 - 20 * fb_width / 640.0f, fb_height / 2 - 100 * fb_height / 480.0f, &matrix);
    vg_lite_scale(2, 2, &matrix);
    vg_lite_scale(fb_width / 640.0f, fb_height / 480.0f, &matrix);

    // Register font
    strcpy(font_params.name, FONT_NAME);
    
    font_params.data        = freesans_vft;
    font_params.data_len    = FONT_VFT_LEN;

    error = vg_lite_register_font(&font, &font_params);
    if (error != VG_LITE_SUCCESS) {
        PRINTF("ERROR: Failed to load vector font (err = %d)!\r\n\r\n", error);
        cleanup();
        return error;
    }

    return error;
}




void APP_JPEGDEC_IRQHandler(void)
{
	BaseType_t xHigherPriorityTaskWoken;

    /* When current frame finished, set s_newFrameDone to true and enables the next descriptor. */
    if ((JPEGDEC_GetStatusFlags(APP_JPEGDEC, 0) & kJPEGDEC_DecodeCompleteFlag) != 0U)
    {
        JPEGDEC_ClearStatusFlags(APP_JPEGDEC, 0, kJPEGDEC_DecodeCompleteFlag);
    }

    /* When current frame finished, set s_newFrameDone to true and enables the next descriptor. */
    if ((JPEGDEC_GetStatusFlags(APP_JPEGDEC, 1) & kJPEGDEC_DecodeCompleteFlag) != 0U)
    {
        JPEGDEC_ClearStatusFlags(APP_JPEGDEC, 1, kJPEGDEC_DecodeCompleteFlag);
    }
    
    xSemaphoreGiveFromISR(jpgISRMutex, &xHigherPriorityTaskWoken);
    PRINTF(".");
    if(xHigherPriorityTaskWoken != pdFALSE )
    {
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

uint32_t jpg_decode(uint8_t *jpg_src_buff, uint32_t jpg_src_buff_size,uint32_t *jpg_width, uint32_t *jpg_height)
{
    static jpegdec_config_t config;
    static int8_t jpgdec_init = 0;
    static int frame = 0;
    uint32_t vglite_format;
    uint32_t source_stride;
    uint32_t output_addr;
    uint32_t status;
    uint32_t delay_count = 2000;
    volatile static uint32_t jpg_status = 0;

    //PRINTF("%d:%d %s\r\n",__LINE__,xTaskGetTickCount(),pcTaskGetName(NULL));
    
    {
        //PRINTF("%d:%d %s\r\n",__LINE__,xTaskGetTickCount(),pcTaskGetName(NULL));
        if (jpgdec_init == 0)
        {
            jpgdec_init = 1;
            /* Init JPEG decoder module. */
            JPEGDEC_GetDefaultConfig(&config);
            config.slots = kJPEGDEC_Slot0 | kJPEGDEC_Slot1; /* Enable 2 slots for switch. */
            JPEGDEC_Init(APP_JPEGDEC, &config);

            /* Configure the descriptors for 2 slots. */
            /* Set source buffer, buffer size. */
            JPEGDEC_SetJpegBuffer(&s_decoderDespt[frame%2].config, (uint8_t *) jpg_src_buff,  jpg_src_buff_size/*jpegimg_10_29Len*/);

            /* Set the buffer for decoded image buffer for JPEG decoder. */
            JPEGDEC_SetOutputBuffer(&s_decoderDespt[0].config, (uint8_t *)s_decode_buf[0], 0);
            JPEGDEC_SetOutputBuffer(&s_decoderDespt[1].config, (uint8_t *)s_decode_buf[1], 0);
            
            /* Parse header to get the frame width, height, pixel format and pixel depth. */
            JPEGDEC_ParseHeader(&s_decoderDespt[frame%2].config);

            s_decoderDespt[1].config.height      = s_decoderDespt[0].config.height;
            s_decoderDespt[1].config.width       = s_decoderDespt[0].config.width;
            s_decoderDespt[1].config.pixelDepth  = s_decoderDespt[0].config.pixelDepth;
            s_decoderDespt[1].config.pixelFormat = s_decoderDespt[0].config.pixelFormat;
            s_decoderDespt[1].config.clearStreamBuf = true;
            s_decoderDespt[1].config.autoStart = true;
            s_decoderDespt[0].config.clearStreamBuf = true;
            s_decoderDespt[0].config.autoStart = true;

            if (s_decoderDespt[0].config.pixelFormat == kJPEGDEC_PixelFormatYUV420)
            {
                vglite_format	 = VG_LITE_NV12;
                source_stride  = VG_LITE_ALIGN(s_decoderDespt[0].config.width, 64);

            }
            else if (s_decoderDespt[0].config.pixelFormat == kJPEGDEC_PixelFormatYUV422)
            {
                vglite_format	 = VG_LITE_YUYV;
                source_stride  = VG_LITE_ALIGN(s_decoderDespt[0].config.width*2, 64);
            }
            else if (s_decoderDespt[0].config.pixelFormat == kJPEGDEC_PixelFormatYUV444)
            {

    #if CONVERT_YUV444TORGB
                vglite_format	 = VG_LITE_RGB888;
                //vglite_format	 = VG_LITE_BGR888;

                source_stride  = VG_LITE_ALIGN(s_decoderDespt[0].config.width*3, 64);
    #else
                vglite_format	 = VG_LITE_YV24;
                source_stride  = VG_LITE_ALIGN(s_decoderDespt[0].config.width*3, 64);
    #endif
            }
            else
            {
            	vglite_format = VG_LITE_YUYV;
            	source_stride  = VG_LITE_ALIGN(s_decoderDespt[0].config.width*2, 64);
            }

            if((vglite_format==VG_LITE_RGB565) || (vglite_format==VG_LITE_BGR565))
            {
                JPEGDEC_SetDecodeOption(&s_decoderDespt[0].config,  s_decoderDespt[0].config.width, true, true);
                JPEGDEC_SetDecodeOption(&s_decoderDespt[1].config,  s_decoderDespt[1].config.width, true, true);
            }
            else
            {
                /* Change the pitch/stride to be a multiple of 64 bytes required for NV12 format */
                JPEGDEC_SetDecodeOption(&s_decoderDespt[0].config,  source_stride , true, true);
                JPEGDEC_SetDecodeOption(&s_decoderDespt[1].config,  source_stride , true, true);
            }

            /* Set the descriptor addresses. */
            JPEGDEC_SetSlotNextDescpt(APP_JPEGDEC, 0, &s_decoderDespt[0]);
            JPEGDEC_SetSlotNextDescpt(APP_JPEGDEC, 1, &s_decoderDespt[1]);

            /* Enable the descriptor to start the decoding. */
            JPEGDEC_EnableSlotNextDescpt(APP_JPEGDEC, 0);

            *jpg_width = s_decoderDespt[0].config.width;
            *jpg_height = s_decoderDespt[0].config.height;
            
        }
        else
        {
            *jpg_width = s_decoderDespt[frame%2].config.width;
            *jpg_height = s_decoderDespt[frame%2].config.height;
            JPEGDEC_SetJpegBuffer(&s_decoderDespt[frame%2].config, (uint8_t *) jpg_src_buff,  jpg_src_buff_size);
            status = JPEGDEC_ParseHeader(&s_decoderDespt[frame%2].config);
           if (status != kStatus_Success)
            {
            // end_time_decode_dc = get_ccount();
                PRINTF("Unsupported JPEG status:0x%x\r\n", status);
                PRINTF("JPEG info w:%u h:%u pixdepth:%u pixfmt:0x%X\r\n",s_decoderDespt[frame%2].config.width, s_decoderDespt[frame%2].config.height,
                		s_decoderDespt[frame%2].config.pixelDepth, s_decoderDespt[frame%2].config.pixelFormat);

                SDK_DelayAtLeastUs(delay_count, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);
                
                return (uint32_t)s_decode_buf[(frame-1)%2];
            }
            //PRINTF("%d Jpeg decode from 0x%x size %d save to 0x%x\r\n",xTaskGetTickCount(),jpg_src_buff,jpg_src_buff_size,s_decode_buf[frame%2]);
            JPEGDEC_SetSlotNextDescpt(APP_JPEGDEC, frame % 2U, &s_decoderDespt[frame % 2U]);
            JPEGDEC_EnableSlotNextDescpt(APP_JPEGDEC, frame % 2U);
            //PRINTF("%d:%d %s\r\n",__LINE__,xTaskGetTickCount(),pcTaskGetName(NULL));
        }

        jpg_status = JPEGDEC_GetStatusFlags(APP_JPEGDEC, frame % 2U);
        while ((jpg_status & (kJPEGDEC_DecodeCompleteFlag)) == 0U)
        {
            if (jpg_status & kJPEGDEC_StreamBufferDoneFlag)
            {
                PRINTF("JPEG stream buffer done status:0x%x\r\n", jpg_status);
            }
            //PRINTF("jpg status:0x%x\r\n", jpg_status);
            vTaskDelay(pdMS_TO_TICKS(2));
            jpg_status = JPEGDEC_GetStatusFlags(APP_JPEGDEC, frame % 2U);
            if ((jpg_status & kJPEGDEC_DecodeCompleteFlag) != 0)
            {
                JPEGDEC_ClearStatusFlags(APP_JPEGDEC, frame % 2U, kJPEGDEC_DecodeCompleteFlag);
                break;
            }
            if ((jpg_status & kJPEGDEC_SwitchInFlag) != 0)
			{
				JPEGDEC_ClearStatusFlags(APP_JPEGDEC, frame % 2U, kJPEGDEC_SwitchInFlag);
				break;
			}

            if ((jpg_status & kJPEGDEC_ErrorFlags) != 0)
			{
                PRINTF("JPEG Decode Error status:0x%x\r\n", jpg_status);
				JPEGDEC_ClearStatusFlags(APP_JPEGDEC, frame % 2U, kJPEGDEC_ErrorFlags&jpg_status);
				output_addr = (uint32_t)s_decode_buf[(frame-1)%2];
				JPEGDEC_Reset(APP_JPEGDEC);
                jpgdec_init = 0;
                frame = 0;
                SDK_DelayAtLeastUs(delay_count, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);
                
                return output_addr;
			}
        }
        output_addr = (uint32_t)s_decode_buf[frame%2];


        frame++;

        /*
		 * Workaround to make it work at 325MHz.
		 * Adding a 2ms delay between the hwjepg decoder "done" flag and before we start using the decoded output.
		 * Otherwise we might be trying to use the data before JPEG decoding is done.
		 */
		SDK_DelayAtLeastUs(delay_count, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);
        //PRINTF("%d:%d %s 0x%x\r\n",__LINE__,xTaskGetTickCount(),pcTaskGetName(NULL),jpg_status);
        
    }
    

    return output_addr;
}

int init_buffer(vg_lite_buffer_t * buffer, vg_lite_buffer_format_t fmt, int width,int height, int stride, uint8_t *mem_source)
{
		//vg_lite_buffer_t buffer;
		memset(buffer, 0, sizeof(buffer));

		 /* Fill in blit information */
		buffer->width	 = width;
		buffer->height	 = height;

		buffer->format = fmt;
		buffer->stride = stride;

		buffer->tiled	 = VG_LITE_LINEAR;
		buffer->compress_mode = VG_LITE_DEC_DISABLE;//VG_LITE_DEC_DISABLE; // DC8000 fbConfig.decMode

		buffer->memory = (uint32_t *) mem_source;
		buffer->address	 = (uint32_t) mem_source;

		buffer->image_mode = VG_LITE_NORMAL_IMAGE_MODE;
		buffer->transparency_mode = VG_LITE_IMAGE_OPAQUE;

	return 1;
}

void gpu_blit(vg_lite_buffer_t *rt, vg_lite_buffer_t * source, vg_lite_buffer_t * logo_source, bool clear, vg_lite_blend_t blend, uint32_t dest_off_x, uint32_t dest_off_y, uint32_t logo_x, uint32_t logo_y)
{
    vg_lite_buffer_t *blitBuffer = source;
    int8_t error = 0;
    vg_lite_matrix_t logo_matrix;
    if (rt == NULL)
    {
        PRINTF("vg_lite_get_renderTarget error\r\n");
        while (1)
            ;
    }

#if CLEAR_COLOR_STRIPE
    vg_lite_rectangle_t rectangle;
    rectangle.width = DEMO_BUFFER_WIDTH / 3;
    rectangle.height = DEMO_BUFFER_HEIGHT / 3;

    rectangle.x = 0;
    rectangle.y = 0;
    vglite_error = vg_lite_clear(target, &rectangle, 0x000000FF);
#endif
    if (clear)
    {
       vg_lite_clear(rt, NULL, 0x005F2F2F);
       vg_lite_finish();
    }
    vg_lite_identity(&matrix);


#if ROTATE_LANDSCAPE_TO_PORTRAIT
    //vg_lite_translate(DEMO_PANEL_WIDTH / 2 , DEMO_PANEL_HEIGHT / 2 , &matrix);
    vg_lite_translate(DEMO_PANEL_WIDTH , 0 , &matrix);
    vg_lite_rotate(90, &matrix);
    //vg_lite_scale(0.5, 0.5, &matrix);
#endif

    vg_lite_translate(dest_off_x , dest_off_y , &matrix);
    error = vg_lite_blit(rt, blitBuffer, &matrix, blend, 0, VG_LITE_FILTER_POINT);
    if (error)
    {
      PRINTF("Error****%d:%s\n", __LINE__, __func__);
      return;
    }

    if (logo_source != 0)
    {
		vg_lite_identity(&logo_matrix);
    	vg_lite_translate(logo_x , logo_y , &logo_matrix);
		error = vg_lite_blit(rt, logo_source, &logo_matrix, blend, 0, VG_LITE_FILTER_POINT);
		if (error)
		{
		  PRINTF("Error****%d:%s\n", __LINE__, __func__);
		  return;
		}
    }

    vg_lite_finish();

    return;
}

void convert_to_rgb888(uint8_t *src, uint8_t *dst, int src_w, int src_h, int dst_w, int dst_h)
{
	vg_lite_buffer_t vg_buffer;
    vg_lite_buffer_t s_blit_source;
    vg_lite_error_t error;

	{


		vg_lite_matrix_t matrix;
		vg_lite_identity(&matrix);
		vg_lite_rectangle_t rect;
        memset(&s_blit_source, 0x0, sizeof(vg_lite_buffer_t));
        memset(&vg_buffer, 0x0, sizeof(vg_lite_buffer_t));

        s_blit_source.format	 = VG_LITE_YUYV;
        s_blit_source.width	     = src_w;
        s_blit_source.height	 = src_h;
        s_blit_source.stride	 = src_w * 2;
        s_blit_source.memory     = (vg_lite_pointer)src;
        s_blit_source.address	 = (uint32_t)src;
        s_blit_source.tiled	 = VG_LITE_LINEAR;
        s_blit_source.compress_mode = VG_LITE_DEC_DISABLE;

        vg_buffer.format	 = VG_LITE_RGB888;
        vg_buffer.width	     = dst_w;
        vg_buffer.height	 = dst_h;
        vg_buffer.stride	 = dst_w * 3;
        vg_buffer.memory     = (vg_lite_pointer)dst;
        vg_buffer.address	 = (uint32_t)dst;
        vg_buffer.tiled	 = VG_LITE_LINEAR;
        vg_buffer.compress_mode = VG_LITE_DEC_DISABLE;

		rect.x = 0;
		rect.y = 0;
		rect.width = src_w;
		rect.height = src_h;

		float scale_factor = dst_h/(float)src_h;
		vg_lite_scale(scale_factor, scale_factor, &matrix);
        vg_lite_translate(0 , 0 , &matrix);
		error = vg_lite_blit_rect(&vg_buffer, &s_blit_source, &rect, &matrix,
													VG_LITE_BLEND_NONE,
				                                    0,
													VG_LITE_FILTER_BI_LINEAR);
		//PRINTF("src=0x%x (%d,%d),dst=0x%x(%d,%d)\r\n",src,src_w,src_h,dst,dst_w,dst_h);
		if (error)
		{
			PRINTF("vg_lite_blit_rect error:0x%x\r\n",error);
		}

		vg_lite_finish();
           
		

	}


}

void resize_convert_to_rgb888(uint8_t *src, uint8_t *dst, int src_w, int src_h, int dst_w, int dst_h)
{
    vg_lite_buffer_t dst_buffer;
    vg_lite_buffer_t s_blit_source;
    vg_lite_matrix_t matrix;
    vg_lite_identity(&matrix);
    vg_lite_rectangle_t rect;
    float scale_factor;
    float scale_factor_w = dst_w/(float)src_w;
    float scale_factor_h = dst_h/(float)src_h;
    int new_h,new_w;
    {
        memset(&s_blit_source, 0x0, sizeof(vg_lite_buffer_t));
        memset(&dst_buffer, 0x0, sizeof(vg_lite_buffer_t));
        
        if (scale_factor_w < scale_factor_h)
        {
            scale_factor = scale_factor_w;
        }
        else
        {
            scale_factor = scale_factor_h;
        }

        new_h = (int)(src_h * scale_factor);
        new_w = (int)(src_w * scale_factor);

        s_blit_source.format	 = VG_LITE_YUYV;
        s_blit_source.width	     = src_w;
        s_blit_source.height	 = src_h;
        s_blit_source.stride	 = src_w * 2;
        
        s_blit_source.tiled	     = VG_LITE_LINEAR;
        s_blit_source.compress_mode = VG_LITE_DEC_DISABLE;
        s_blit_source.memory     = (vg_lite_pointer)src;
        s_blit_source.address	 = (uint32_t)src;

        dst_buffer.format	 = VG_LITE_BGR888;
        dst_buffer.width	 = new_w;
        dst_buffer.height	 = new_h;
        dst_buffer.stride	 = new_w * 3;
        dst_buffer.tiled	     = VG_LITE_LINEAR;
        dst_buffer.compress_mode = VG_LITE_DEC_DISABLE;
        
        

        dst_buffer.memory     = (vg_lite_pointer)(dst + (dst_h - new_h)/2 * dst_w * 3 + (dst_w - new_w)/2 * 3);
        dst_buffer.address	 = (uint32_t)(dst + (dst_h - new_h)/2 * dst_w * 3 + (dst_w - new_w)/2 * 3);
        

        rect.x = 0;
        rect.y = 0;
        rect.width = src_w;
        rect.height = src_h;
        vg_lite_scale(scale_factor, scale_factor, &matrix);
        
        
    
        //vg_lite_clear(&dst_buffer, NULL, 0xFF0F0F0F);
        //vg_lite_finish();
        vg_lite_error_t error = vg_lite_blit_rect(&dst_buffer, &s_blit_source, &rect, &matrix,
            VG_LITE_BLEND_NONE,
            0,
            VG_LITE_FILTER_BI_LINEAR);
        if (error != VG_LITE_SUCCESS)
        {
            PRINTF("Resize failed 0x%x, src:0x%x, dst:0x%x\r\n",error,src,dst);
        } 
         
        vg_lite_finish();

    }
}

void reszie_rotate(uint8_t *src, uint8_t *dst, int src_w, int src_h,int rect_x,int rect_y,int rect_w,int rect_h, int dst_w, int dst_h, float angle,float *saved_rotated_matrix)
{
    #define ABS(x)               (((x) < 0)    ? -(x) :  (x))
    vg_lite_buffer_t dst_buffer;
    vg_lite_buffer_t s_blit_source;
    vg_lite_rectangle_t rect;
    vg_lite_matrix_t rotate_matrix;

    memset(&s_blit_source, 0x0, sizeof(vg_lite_buffer_t));
    memset(&dst_buffer, 0x0, sizeof(vg_lite_buffer_t));

    s_blit_source.format	 = VG_LITE_YUYV;
    s_blit_source.width	     = src_w;
    s_blit_source.height	 = src_h;
    s_blit_source.stride	 = src_w * 2;
    s_blit_source.memory     = (vg_lite_pointer)src;
    s_blit_source.address	 = (uint32_t)src;
    s_blit_source.tiled	     = VG_LITE_LINEAR;
    s_blit_source.compress_mode = VG_LITE_DEC_DISABLE;

    rect.x = rect_x;
    rect.y = rect_y;
    rect.width = rect_w;
    rect.height = rect_h;

    vg_lite_identity(&rotate_matrix);
    vg_lite_translate(rect.width / 2,  rect.height / 2, &rotate_matrix);
	vg_lite_rotate(angle, &rotate_matrix);

    float cos = ABS(rotate_matrix.m[0][0]);
	float sin = ABS(rotate_matrix.m[0][1]);

	float new_w = ((rect.height * sin) + (rect.width * cos));
	float new_h = ((rect.height * cos) + (rect.width * sin));
	float scale = (float)dst_w / MAX(new_w, new_h);

    vg_lite_scale(scale, scale, &rotate_matrix);
	vg_lite_translate(-(rect.width / 2), -(rect.height / 2), &rotate_matrix);

    rotate_matrix.m[0][2] += (dst_w / 2) - rect.width / 2;
	rotate_matrix.m[1][2] += (dst_h / 2) - rect.height / 2;

    memcpy(saved_rotated_matrix, rotate_matrix.m, 3 * 3 * sizeof(float));

    dst_buffer.format	 = VG_LITE_RGB888;
    dst_buffer.width	     = dst_w;
    dst_buffer.height	 = dst_h;
    dst_buffer.stride	 = dst_w * 3;
    dst_buffer.memory     = (vg_lite_pointer)(dst);
    dst_buffer.address	 = (uint32_t)dst;
    dst_buffer.tiled	     = VG_LITE_LINEAR;
    dst_buffer.compress_mode = VG_LITE_DEC_DISABLE;

    vg_lite_clear(&dst_buffer, NULL, 0x00000000);
    vg_lite_finish();
    //PRINTF("rotate:src=0x%x,src_w=%d,src_h=%d,rect_x=%d,rect_y=%d,rect_w=%d,rect_h=%d,dst=0x%x,dst_w=%d,dst_h=%d,angle=%f\r\n",
     //      src, src_w, src_h, rect_x, rect_y, rect_w, rect_h, dst, dst_w, dst_h,angle);
    vg_lite_error_t error = vg_lite_blit_rect(&dst_buffer, &s_blit_source, &rect, &rotate_matrix, VG_LITE_BLEND_NONE, 0, VG_LITE_FILTER_POINT);
    if (error != VG_LITE_SUCCESS)
    {
        PRINTF("Rotate&resize failed 0x%x\r\n",error);
    }
    
    vg_lite_finish();

}

void draw_rectangles(vg_lite_buffer_t *rt, int left,int top, int right, int bottom) 
{

    int line_clolor = 0xff0000ff;

    vg_lite_rectangle_t rect_top = { left, top, right-left, 6 }; // top
    vg_lite_clear(rt, &rect_top, line_clolor);
    vg_lite_rectangle_t rect_right = { right, top, 6, bottom-top }; // right
    vg_lite_clear(rt, &rect_right, line_clolor);
    vg_lite_rectangle_t rect_bottom = { left, bottom, right-left, 6 }; // bottom
    vg_lite_clear(rt, &rect_bottom, line_clolor);
    vg_lite_rectangle_t rect_left = { left, top, 6, bottom-top }; // left
    vg_lite_clear(rt, &rect_left, line_clolor);

}


#define LINE_BOARDER 6

static int16_t lines_path_data[12*21+1]  __attribute__((aligned(64))) ={0x0};

static vg_lite_path_t line_path __attribute__((aligned(64))) = {{0, 0,         // left,top
    640, 480},          // right,bottom
   VG_LITE_HIGH,      // quality
   VG_LITE_S16,        //
   {0},               // uploaded
   sizeof(lines_path_data), // path length
   lines_path_data,         // path data
   1};

void insert_line_path_data(int16_t id,int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    lines_path_data[id*12+0] = 2;
    lines_path_data[id*12+1] = x0;
    lines_path_data[id*12+2] = y0;

    lines_path_data[id*12+3] = 4;
    lines_path_data[id*12+4] = x1; //end
    lines_path_data[id*12+5] = y1;

    lines_path_data[id*12+6] = 4;
    lines_path_data[id*12+7] = x1+LINE_BOARDER; //end
    lines_path_data[id*12+8] = y1+LINE_BOARDER;

    lines_path_data[id*12+9] = 4;
    lines_path_data[id*12+10] = x0+LINE_BOARDER; //end
    lines_path_data[id*12+11] = y0+LINE_BOARDER;
}

void draw_21lines(vg_lite_buffer_t *rt, uint32_t color,int16_t kp[21][2])
{

	vg_lite_matrix_t matrix;
	vg_lite_identity(&matrix);
	vg_lite_translate(OFFSET_X, 0, &matrix);

    
    insert_line_path_data(0,(int16_t)kp[0][0],(int16_t)kp[0][1],(int16_t)kp[1][0],(int16_t)kp[1][1]);
    insert_line_path_data(1,(int16_t)kp[1][0],(int16_t)kp[1][1],(int16_t)kp[2][0],(int16_t)kp[2][1]);
    insert_line_path_data(2,(int16_t)kp[2][0],(int16_t)kp[2][1],(int16_t)kp[3][0],(int16_t)kp[3][1]);
    insert_line_path_data(3,(int16_t)kp[3][0],(int16_t)kp[3][1],(int16_t)kp[4][0],(int16_t)kp[4][1]);

    
    insert_line_path_data(4,(int16_t)kp[0][0],(int16_t)kp[0][1],(int16_t)kp[5][0],(int16_t)kp[5][1]);
    insert_line_path_data(5,(int16_t)kp[5][0],(int16_t)kp[5][1],(int16_t)kp[6][0],(int16_t)kp[6][1]);
    insert_line_path_data(6,(int16_t)kp[6][0],(int16_t)kp[6][1],(int16_t)kp[7][0],(int16_t)kp[7][1]);
    insert_line_path_data(7,(int16_t)kp[7][0],(int16_t)kp[7][1],(int16_t)kp[8][0],(int16_t)kp[8][1]);

    insert_line_path_data(8,(int16_t)kp[5][0],(int16_t)kp[5][1],(int16_t)kp[9][0],(int16_t)kp[9][1]);
    insert_line_path_data(9,(int16_t)kp[9][0],(int16_t)kp[9][1],(int16_t)kp[10][0],(int16_t)kp[10][1]);
    insert_line_path_data(10,(int16_t)kp[10][0],(int16_t)kp[10][1],(int16_t)kp[11][0],(int16_t)kp[11][1]);
    insert_line_path_data(11,(int16_t)kp[11][0],(int16_t)kp[11][1],(int16_t)kp[12][0],(int16_t)kp[12][1]);

    insert_line_path_data(12,(int16_t)kp[9][0],(int16_t)kp[9][1],(int16_t)kp[13][0],(int16_t)kp[13][1]);
    insert_line_path_data(13,(int16_t)kp[13][0],(int16_t)kp[13][1],(int16_t)kp[14][0],(int16_t)kp[14][1]);
    insert_line_path_data(14,(int16_t)kp[14][0],(int16_t)kp[14][1],(int16_t)kp[15][0],(int16_t)kp[15][1]);
    insert_line_path_data(15,(int16_t)kp[15][0],(int16_t)kp[15][1],(int16_t)kp[16][0],(int16_t)kp[16][1]);

    insert_line_path_data(16,(int16_t)kp[0][0],(int16_t)kp[0][1],(int16_t)kp[17][0],(int16_t)kp[17][1]);
    insert_line_path_data(17,(int16_t)kp[13][0],(int16_t)kp[13][1],(int16_t)kp[17][0],(int16_t)kp[17][1]);
    insert_line_path_data(18,(int16_t)kp[17][0],(int16_t)kp[17][1],(int16_t)kp[18][0],(int16_t)kp[18][1]);
    insert_line_path_data(19,(int16_t)kp[18][0],(int16_t)kp[18][1],(int16_t)kp[19][0],(int16_t)kp[19][1]);
    insert_line_path_data(20,(int16_t)kp[19][0],(int16_t)kp[19][1],(int16_t)kp[20][0],(int16_t)kp[20][1]);

    vg_lite_draw(rt, &line_path, VG_LITE_FILL_EVEN_ODD, &matrix, VG_LITE_BLEND_NONE, color);

}

static int16_t circle_path_data[] = {
    2, 128, 0,
    8, 131, 83, 40, 150, -38, 122,
    8, -118, 100, -155, -6, -106, -72,
    8, -61, -143, 51, -147, 100, -80,
    8, 118, -57, 128, -29, 128, 0,
    0
 };
 
 static vg_lite_path_t circle_path = {{-128, -128,         // left,top
                               128, 128},          // right,bottom
                              VG_LITE_HIGH,      // quality
                              VG_LITE_S16,        // S16 coordinate range
                              {0},               // uploaded
                              sizeof(circle_path_data), // path length
                              circle_path_data,         // path data
                              1};
void draw_circle(vg_lite_buffer_t *rt, int16_t x, int16_t y, int16_t r, uint32_t color)
{
    vg_lite_matrix_t circle_matrix;
    vg_lite_identity(&circle_matrix);
    vg_lite_translate(x, y, &circle_matrix);

    vg_lite_scale(0.08, 0.08, &circle_matrix);

    vg_lite_draw(rt, &circle_path, VG_LITE_FILL_EVEN_ODD, &circle_matrix, VG_LITE_BLEND_NONE, color);
}


static int32_t dbg_angle=0;
static int16_t dbg_lm_kps[21][2];
static float    lm_left_hand;
static int32_t lm_has_hand;
static int16_t lm_kps[21][2];
static uint32_t gesture_type;
static uint32_t gesture_kps;

static const char *hands[2] = {
		"Left Hand",
		"Right Hand"
};



void redraw_img()
{
    vg_lite_buffer_t preview_buffer;
	vg_lite_matrix_t font_matrix;
    char title[120] = {0};
    
	font_attribs.is_vector_font = vg_lite_is_vector_font(font);
	title_attribs.is_vector_font = vg_lite_is_vector_font(font);
    {

        vg_lite_buffer_t *rt = VGLITE_GetRenderTarget(&window);
        if (rt == NULL)
        {
            PRINTF("vg_lite_get_renderTarget error\r\n");
            while (1)
                ;
        }

        // Clear screen to white.
        vg_lite_clear(rt, NULL, 0xFFFFFFFF);

        init_buffer(&preview_buffer, VG_LITE_YUYV, JPG_WIDTH, JPG_HEIGHT, JPG_WIDTH*2, (uint8_t *)preview_buffer_addr);


#if DEMO_PANEL_HEIGHT == 1280
        vg_lite_buffer_t logo_buffer;
        //init_buffer(&logo_buffer, VG_LITE_RGB888, 640, 240, 640*3, (uint8_t *)NXP_logo);

        gpu_blit(rt, &preview_buffer, NULL,0, VG_LITE_BLEND_NONE, OFFSET_X, 0, 40, 800);
#else
        gpu_blit(rt, &preview_buffer, 0,0, VG_LITE_BLEND_NONE, OFFSET_X, 0,0,0);
#endif
        int offset_y = 100;
        int offset_x = 30;
#if DEMO_PANEL == DEMO_PANEL_RASPI_7INCH
        offset_y = 30;
        offset_x = DEMO_PANEL_WIDTH - 100;
#else
        offset_y = JPG_HEIGHT + 80;
#endif
        if (lm_has_hand)
        {
        	int hand_idx = 0;

            int circle_color = 0xff0000ff;
            if (lm_left_hand> 0.5)
            {
                circle_color = 0xff0000ff;
                hand_idx = 1;
            }
            else
            {
                circle_color = 0xffff0000;
                hand_idx = 0;
            }

            draw_21lines(rt,0xff00ff00,lm_kps);

            for (int i = 0; i < 21; i++)
            {
            	//PRINTF("%d,%d-",(int16_t)lm_kps[i][0]+OFFSET_X, (int16_t)lm_kps[i][1]);
                draw_circle(rt, (int16_t)lm_kps[i][0]+OFFSET_X, (int16_t)lm_kps[i][1], 5, circle_color);
            }
            //PRINTF("\r\n");
            vg_lite_identity(&font_matrix);
            vg_lite_translate(offset_x, offset_y, &font_matrix);
            sprintf(title, "%s : %s",hands[hand_idx],labels[gesture_type]);
            vg_lite_draw_text(rt, title, font,
                                    0, 0, &font_matrix, VG_LITE_BLEND_SRC_OVER, &font_attribs);
            vg_lite_finish();
        }

        vg_lite_identity(&font_matrix);
        vg_lite_translate(offset_x, offset_y + 80, &font_matrix);
        sprintf(title, "Model inf: %d FPS",(int)gesture_kps);
        vg_lite_draw_text(rt, title, font,
                                0, 0, &font_matrix, VG_LITE_BLEND_SRC_OVER, &font_attribs);
        vg_lite_finish();

#if DEMO_PANEL_HEIGHT == 1280
        vg_lite_identity(&font_matrix);
		vg_lite_translate(70, 1280 - 120, &font_matrix);
		sprintf(title, "Hand Gesture Recognition");
		vg_lite_draw_text(rt, title, font,
								0, 0, &font_matrix, VG_LITE_BLEND_SRC_OVER, &title_attribs);
		vg_lite_finish();
#endif

#if 0//preview resize buffer
#define RESIZE_PREVIEW_OFFSETX	30
        vg_lite_buffer_t resize_buffer;
        vg_lite_matrix_t resize_matrix;

        vg_lite_identity(&resize_matrix);
        vg_lite_translate(RESIZE_PREVIEW_OFFSETX, 800, &resize_matrix);
		init_buffer(&resize_buffer, VG_LITE_BGR888, PALM_MODEL_IN_W, PALM_MODEL_IN_H, PALM_MODEL_IN_W*3, palm_model_buffer);
		vg_lite_blit(rt, &resize_buffer, &resize_matrix, VG_LITE_BLEND_SRC_OVER, 0, VG_LITE_FILTER_POINT);



        vg_lite_buffer_t rotate_buffer;
        vg_lite_matrix_t rotate_matrix;

        vg_lite_identity(&rotate_matrix);
        vg_lite_translate(300, 800, &rotate_matrix);
		init_buffer(&rotate_buffer, VG_LITE_RGB888, LANDMARK_MODEL_IN_W, LANDMARK_MODEL_IN_H, LANDMARK_MODEL_IN_W*3, landmark_model_buffer);
		vg_lite_blit(rt, &rotate_buffer, &rotate_matrix, VG_LITE_BLEND_SRC_OVER, 0, VG_LITE_FILTER_POINT);




#endif
        vg_lite_finish();

        VGLITE_SwapBuffers(&window);

    }

    

    return;
}

static uint32_t model_jpg_decode_addr;
void model_input_jpg_decode(char *pBuf, uint32_t imagesize)
{
	uint32_t width, height;

	model_jpg_decode_addr = jpg_decode((uint8_t *)pBuf, imagesize, &width, &height);
}

uint32_t getTime()
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}


void vglite_task(void *param)
{
	int st;
	const uint32_t sleep_cnt = 80;

	int n_start, display_n =0;
    uint32_t startTime, time, n = 0, fps_x_1000=0;

    dis_msg_strcut_t ulReceivedValue;

	BOARD_PrepareVGLiteController();
	st = init_vg_lite();
	if (st)
	{
		PRINTF("init_vg_lite failed: init_vg_lite() returned error %d\r\n", st);
		while (1)
			;
	}

    startTime = getTime();
    xTimerStart(redrawTimer, 0);
    ulReceivedValue.cmd = MSG_VGLITE_INIT_COMPLETE_CMD;
    send_res_to_eiq_task(&ulReceivedValue);
	while(1)
	{
        if(xQueueReceive(disQueue, &ulReceivedValue, pdMS_TO_TICKS(sleep_cnt)) == pdTRUE)
        {
            // wake by model task
            //PRINTF("vglit recv:%d\r\n",ulReceivedValue.cmd);
            n_start = xTaskGetTickCount();
            if (ulReceivedValue.cmd == MSG_RESIZE_REQ_CMD)
            {//resize
                
            }
            else if (ulReceivedValue.cmd == MSG_ROTATE_REQ_CMD)
            {//rotate

            	if(ulReceivedValue.has_hand > 0)
				{
					memcpy(dbg_lm_kps, ulReceivedValue.dbg_lm_kps, sizeof(int16_t)*42);

					uint32_t x = ulReceivedValue.rotate.rect_left;
					uint32_t y = MAX(ulReceivedValue.rotate.rect_top - ((640 - JPG_HEIGHT ) >> 1), 0);
					//PRINTF("=%d,%d---",x,y);
					for (int i = 0; i < 21; i++)
					{
						int16_t x_before = ulReceivedValue.lm_kps[i][0];
						int16_t y_before = ulReceivedValue.lm_kps[i][1];
						ulReceivedValue.lm_kps[i][0] = MIN(x_before + x, 640);
						ulReceivedValue.lm_kps[i][1] = MIN(y_before + y, 480);
						//PRINTF("%d,%d-",(int16_t)x_before, (int16_t)y_before);
					}
					//PRINTF("\r\n");
					memcpy(lm_kps, ulReceivedValue.lm_kps, sizeof(int16_t)*42);

					lm_left_hand = ulReceivedValue.left_hand;
					gesture_type = ulReceivedValue.gesture_type;

				}
				lm_has_hand = ulReceivedValue.has_hand;
				gesture_kps = ulReceivedValue.lm_fps;

            	dbg_angle = ulReceivedValue.palm_angle;
            	uint32_t input_addr;
            	if (model_jpg_decode_addr!= 0)
            		input_addr = model_jpg_decode_addr;
            	else
            		input_addr = preview_buffer_addr;

            	{
					// mapping the points to USB camera's input, without a black padding
					uint32_t padding_y = (640 - JPG_HEIGHT ) >> 1;
					reszie_rotate((uint8_t *)input_addr, (uint8_t *)ulReceivedValue.dst_addr,
							JPG_WIDTH, JPG_HEIGHT, ulReceivedValue.rotate.rect_left, MAX(ulReceivedValue.rotate.rect_top - padding_y, 0),
							ulReceivedValue.rotate.rect_width, ulReceivedValue.rotate.rect_height, ulReceivedValue.dst_w, ulReceivedValue.dst_h,
							ulReceivedValue.rotate.angle, ulReceivedValue.rotate.saved_rotated_matrix);
					ulReceivedValue.cmd = MSG_ROTATE_RES_CMD;
					model_jpg_decode_addr = 0;
					send_res_to_eiq_task(&ulReceivedValue);
            	}
            }
            else if (ulReceivedValue.cmd == MSG_FRAME_REQ_CMD)
            {
                if(ulReceivedValue.has_hand > 0)
                {
                    memcpy(dbg_lm_kps, ulReceivedValue.dbg_lm_kps, sizeof(int16_t)*42);

                    uint32_t x = ulReceivedValue.rotate.rect_left;
                    uint32_t y = MAX(ulReceivedValue.rotate.rect_top - ((640 - JPG_HEIGHT ) >> 1), 0);
                    //PRINTF("**%d,%d---",x,y);
                    for (int i = 0; i < 21; i++)
                    {
                    	int16_t x_before = ulReceivedValue.lm_kps[i][0];
						int16_t y_before = ulReceivedValue.lm_kps[i][1];
						ulReceivedValue.lm_kps[i][0] = MIN(x_before + x, 640);
						ulReceivedValue.lm_kps[i][1] = MIN(y_before + y, 480);
                    	//PRINTF("%d,%d-",(int16_t)x_before, (int16_t)y_before);
                    }
                    //PRINTF("\r\n");
                    memcpy(lm_kps, ulReceivedValue.lm_kps, sizeof(int16_t)*42);
                    
                    lm_left_hand = ulReceivedValue.left_hand;
                    gesture_type = ulReceivedValue.gesture_type;
                    
                }
                lm_has_hand = ulReceivedValue.has_hand;
                gesture_kps = ulReceivedValue.lm_fps;
                if (get_latest_jpg(JPEG_EIQ_ID,model_input_jpg_decode) == 0)
                {
                    resize_convert_to_rgb888((uint8_t *)model_jpg_decode_addr, (uint8_t *)ulReceivedValue.dst_addr,
                    		JPG_WIDTH,JPG_HEIGHT,ulReceivedValue.dst_w, ulReceivedValue.dst_h);

                    ulReceivedValue.cmd = MSG_FRAME_RES_CMD;
                    send_res_to_eiq_task(&ulReceivedValue);
                }
                
            }
            else if (ulReceivedValue.cmd == MSG_REDRAW_CMD)
            {

            	 // timeout redraw display
				n_start = xTaskGetTickCount();
				if (get_latest_jpg(JPEG_DIS_ID,preview_decode) == 0)
				{
					redraw_img();
					n++;
				}
				display_n = xTaskGetTickCount() - n_start;
            }
        }
        else
        {

        }

        if (n >= 60)
        {
            time       = getTime() - startTime;
            fps_x_1000 = (n * 1000 * 1000) / time;
            PRINTF("Display %d frames in %d mSec: %d.%d FPS, Display cost %dms\r\n", n, time, fps_x_1000 / 1000, fps_x_1000 % 1000,display_n);
            n         = 0;

            startTime = getTime();
        }

    }
}

void send_req_to_dis_task(dis_msg_strcut_t *msg)
{
    BaseType_t st;
	st = xQueueSend(disQueue, msg, 0);
    if (st != pdPASS)
        PRINTF("\r\neiq send %d failed\r\n",msg->cmd);
}
static void redraw_timer_cb( TimerHandle_t xExpiredTimer )
{
	dis_msg_strcut_t ulReceivedValue;
	ulReceivedValue.cmd = MSG_REDRAW_CMD;
	xQueueSend(disQueue, &ulReceivedValue,0);
}

void demo_display_init()
{
    jpgISRMutex = xSemaphoreCreateBinary();
    if (jpgISRMutex == NULL) {
        PRINTF("create jpgISRMutex error\r\n");
        while (1);
    }

	demo_display_buffer_list_init();

    disQueue = xQueueCreate(2, sizeof(dis_msg_strcut_t));
    redrawTimer = xTimerCreate((const char * const)"Timer1",(const TickType_t)pdMS_TO_TICKS(80),
    		(const BaseType_t)pdTRUE,
			(void*)1,
			redraw_timer_cb);
	if (xTaskCreate(vglite_task, "vglite_task", configMINIMAL_STACK_SIZE + 2000, NULL, 5, NULL) != pdPASS)
	{
		PRINTF("create vglite task error\r\n");
		while (1)
			;
	}
}


