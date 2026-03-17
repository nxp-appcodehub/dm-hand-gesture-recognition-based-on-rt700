/*
 * Copyright 2020-2022 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "board_init.h"
#include "demo_config.h"
#include "demo_info.h"
#include "fsl_debug_console.h"

#include "app.h"
#include "demo_display.h"
#include "fsl_utick.h"
#include "eiq_app.h"


int main(void)
{
	BOARD_InitHardware();

	demo_display_init();

	usb_app_init();

	eiq_task_init();

	vTaskStartScheduler();

	while (1)
	{
		;
	}
}

void vApplicationIdleHook( void )
{

}

void vApplicationStackOverflowHook( TaskHandle_t xTask,
                                        char * pcTaskName )
{
	PRINTF("%s stack overflow\r\n",pcTaskName);
}


void vGetTaskCPUUsage(void)
{
    TaskStatus_t *pxTaskStatusArray;
    UBaseType_t uxArraySize, x;
    uint32_t ulTotalRunTime;


    uxArraySize = uxTaskGetNumberOfTasks();

    pxTaskStatusArray = pvPortMalloc(uxArraySize * sizeof(TaskStatus_t));

    if(pxTaskStatusArray != NULL)
    {
        uxArraySize = uxTaskGetSystemState(pxTaskStatusArray, uxArraySize, &ulTotalRunTime);
        PRINTF("\r\n");
        for(x = 0; x < uxArraySize; x++)
        {
            PRINTF("Task: %s, CPU Loading: %.1f%%\r\n",
                   pxTaskStatusArray[x].pcTaskName,
                   ((float)pxTaskStatusArray[x].ulRunTimeCounter / ulTotalRunTime) * 100);
        }
        PRINTF("\r\n");
        vPortFree(pxTaskStatusArray);
    }
}

uint32_t ulHighTimerValue = 0;

static void UTickCallback(void)
{
	ulHighTimerValue ++;
}

int32_t ulHighFrequencyTimerValue()
{
	return ulHighTimerValue;
}

void vConfigureTimerForRunTimeStats(void)
{
    CLOCK_AttachClk(kFRO1_DIV2_to_UTICK0_CLK);
    CLOCK_SetClkDiv(kCLOCK_DivUtick0Clk, 96U);

    UTICK_Init(UTICK0);
    UTICK_SetTick(UTICK0, kUTICK_Repeat, 10 - 1, UTickCallback);
}
