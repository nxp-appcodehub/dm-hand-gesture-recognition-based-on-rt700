/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef _LOW_LATENCY_BLOCK_POOL_H_
#define _LOW_LATENCY_BLOCK_POOL_H_

#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"
#ifdef __cplusplus
extern "C"
{
#endif
    /*
     * Low-Latency Block Pool (LLBP)
     *
     * A thread-safe, N-way, M-consumer (N,M >= 1) block pool implementation optimized for
     * low-latency scenarios. This pool is specifically designed for consumers that require
     * access to the most up-to-date produced data blocks.
     *
     * Key Features:
     * - Prioritizes latest data: In case of slow consumers causing data loss, the pool
     *   overwrites the oldest data within the SAME way while preserving data isolation
     *   between different ways.
     * - Thread-safe design: Supports multiple producers and consumers while maintaining
     *   data consistency.
     *
     * Usage Constraints:
     * 1. Cross-block Production: Not supported in a single API call. Users must split
     *    such operations into multiple API calls.
     * 2. Thread Safety: While threads can operate on multiple ways (e.g., in scanning mode),
     *    concurrent access to the same way by multiple producer/consumer threads is PROHIBITED.
     * 3. Multi-threading: When multiple threads share the same code that works in way-scan mode,
          then proper thread-safe way-to-thread assignment tracking is mandatory by user.
     *
     * Common Use Cases:
     *
     * 1. Basic Configuration
     *    - Producers: N DMA channel handlers (can share less DMA IRQ slot(s))
     *    - Consumer: Single background thread
     *
     * 2. Multi-threaded Configuration
     *    - Producers: N DMA channel handlers (can share less DMA IRQ slot(s))
     *    - Consumers: M threads sharing the same code that scans ways to "search food"
     *    - Requirements: Thread-safe way-to-thread assignment tracking, done by user
     *
     * 3. Advanced Multi-threaded Configuration
     *    - Producers: N DMA channel handlers (can share less DMA IRQ slot(s))
     *    - Consumers: 1 host thread + M worker threads
     *    - Operation Flow:
     *      a. DMA IRQs signal consumer host thread
     *      b. Host thread invokes LLBP_AdvAPI_SingleCallerThread_ScanAndConsume with pfnConsume
     *      c. Worker threads are awakened via pfnConsume callback
     *      d. Host thread manages way-to-worker assignment to prevent conflicts
     *
     * !IMPORTANT!: Proper synchronization of way-to-thread assignments is critical for all
     * multi-threaded configurations to prevent concurrent access to the same way.
     */


/* Configuration Constants */
#define LLBP_CFG_ALIGN 16

// #define LLBP_CFG_DISALLOW_REPLACE_NEW

#ifndef LLBP_CFG_DISALLOW_REPLACE_NEW
#define LLBP_ALLOW_REPLACE_NEW
#endif

#define LLBP_CALC_BLOCK_CNT 0

#ifdef _MSC_VER
#include "windows.h"
extern CRITICAL_SECTION g_cs;
#define LLBP_MUTEX_TAKE() EnterCriticalSection(&g_cs)
#define LLBP_MUTEX_GIVE() LeaveCriticalSection(&g_cs)
#else
#define LLBP_MUTEX_TAKE() taskENTER_CRITICAL()
#define LLBP_MUTEX_GIVE() taskEXIT_CRITICAL()
#endif


/* >>> code for developer to debug >>> */
#ifdef _MSC_VER
#define LLBP_CFG_DBG_WAY_CNT 4
void UserCheckOnAsyncConsume(int newNdx, int oldNdx, char* pDat);
#define LLBP_DEBUG_CHECK_ASYNC_BEGIN_CONSUME

void UserOnNoFreeBlock(void);
#define LLBP_DEBUG_ON_NO_FREE_BLOCK
#endif

#define LLBP_HEADER_SIZE (96)
/* <<< */

typedef enum {
    LLBP_OK = 0,
    LLBP_ERROR = -1,
    LLBP_ERROR_INVALID_PARAM = -2,
    LLBP_ERROR_NO_FREE_BLOCK = -3,
    // ...
} LLBP_Error_enum;


/* Type Definitions */
typedef void* LLBP_Handle_t;
typedef void (*pfnConsume_t)(char* pBk, uint32_t blk_size);
/**
* @brief Create the pool, user provide a single memory block for both pool object and data
* @param wayCnt Number of ways in the pool
* @param consumerThreadCnt Number of consumer threads
* @param blockCnt Number of blocks (use LLBP_CALC_BLOCK_CNT for auto
* calculation)
* @param blockSize Size of each block in bytes
* @param pMem Memory area for the pool
* @param memSize Size of the provided memory area
* @return Handle to the created pool, NULL if initialization fails
*/
LLBP_Handle_t LLBP_Create(char wayCnt,
                        uint32_t consumerThreadCnt,
                        uint32_t blockCnt,
                        uint32_t blockSize,
                        char* pMem,
                        size_t memSize);

/**
* @brief Asynchronously produces data in the pool
* @param hLLBP Handle to the pool
* @param wayNdx Way index to produce to
* @param byteProduced Number of bytes produced in this call
* @param pByteCanProduce NULL or number of bytes can produce for next time
* @param ppPdDst Pointer to receive the destination buffer for production
* @return >=0 on success, negative values on error
*         >=0: How many bytes really produced to the pool
          -2: wrong parameter
*         -3: no available blocks
*         - -(1<<30) - byteCanProduce: producer overflowed a block
* @remark We do NOT allow cross-block producing, so return may be less than byteProduced
* @remark each async producing requries 2 invokes of this API, and to stop async producing,
*         call with byteToProduce set to 0 and ppPdDst set to NULL. If the async producing
*         is consequtive, a single call can both complete current producing and start next
*         producing. To work with DMA with auto ping-pong like feature, first trigger a 
*         dummy IRQ with software, and in IRQ handler call this API to submit next producing.
*         Make sure to stop DMA after the final submitted producing is completed!
*/
int LLBP_AsyncProduce(LLBP_Handle_t hLLBP,
                    uint32_t wayNdx,
                    size_t byteToProduce,
                    size_t *pByteCanProduce,
                    char** ppPdDst);

/**
* @brief Synchronously produces data in the pool
* @param hLLBP Handle to the pool
* @param wayNdx Way index to produce to
* @param byteToPd Number of bytes to produce
* @param pcSrc Source data to be produced
* @return Number of bytes produced, negative on error
* @remark We do NOT allow cross-block producing, so return may be less than byteToPd
*/
int LLBP_Produce(LLBP_Handle_t hLLBP,
                uint32_t wayNdx,
                size_t byteToPd,
                const char* pcSrc);

/**
* @brief Begins asynchronous consumption from a way
* @param hLLBP Handle to the pool
* @param wayNdx Way index to consume from
* @param isWantOld non-zero to get old block instead of new (up-to-date) block
* @return Pointer to the data block, NULL if no data available
*/
char* LLBP_AsyncBeginConsume(LLBP_Handle_t hLLBP, int32_t wayNdx, uint32_t isWantOld);

/**
* @brief Completes asynchronous consumption
* @param hLLBP Handle to the pool
* @param wayNdx Way index that was being consumed
*/
void LLBP_AsyncCompleteConsume(LLBP_Handle_t hLLBP, int32_t wayNdx);

/**
* @brief Synchronously consumes data from a way
* @param hLLBP Handle to the pool
* @param wayNdx Way index to consume from
* @param isWantOld non-zero to get old block instead of new (up-to-date) block
* @param pNULLorBuf Buffer to copy data to (can be NULL)
* @param pNULLorFnConsume Callback function to process data (can be NULL)
* @return 0 on success, -1 if no data available
* @remark pNULLorFnConsume must NOT call LLBP APIs to avoid dead-lock!
*/
int LLBP_Consume(LLBP_Handle_t hLLBP,
                int32_t wayNdx, uint32_t isWantOld,
                char* pNULLorBuf,
                pfnConsume_t pNULLorFnConsume);

/**
* @brief Advanced API to scan and consume data from all ready ways
* @param hLLBP Handle to the pool
* @param pfnConsume Callback function to process data
* @return Number of ways that were consumed
* @remark This API must NOT reenter! i.e., only single thread can call this
*/
uint32_t LLBP_AdvAPI_SingleCallerThread_ScanAndConsume(LLBP_Handle_t hLLBP,
                                    pfnConsume_t pfnConsume);

#ifdef __cplusplus
}
#endif

#endif /* _LOW_LATENCY_BLOCK_POOL_H_ */
