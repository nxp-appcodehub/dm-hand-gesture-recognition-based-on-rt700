/*
 * Copyright 2019 NXP
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "lowlatencyblockpool.h"
#include <stdio.h>
#include "fsl_debug_console.h"

#define ADDR_OFFSET	64

#define LLBP_CLIP_SIZE(s1, s2)                                                 \
  do {                                                                         \
    if ((s1) > (s2))                                                           \
      (s1) = (s2);                                                             \
  } while (0)

uint32_t
CLZ32(uint32_t u32Dat)
{
  uint32_t i;
  for (i = 0; i < 32; i++, u32Dat <<= 1) {
    if (u32Dat & 0x80000000)
      return i;
  }
  return i;
}

int32_t
TakeFrom32BitBM(volatile uint32_t* pBm)
{
  uint32_t bmBkup = pBm[0];
  int32_t ret = 31 - (int32_t)CLZ32(pBm[0]);
  if (ret >= 0)
    pBm[0] &= ~(1 << ret);
  return ret;
}

void
GiveTo32BitBM(volatile uint32_t* pBm, uint32_t ndx)
{
  uint32_t bmBkup = pBm[0];
  pBm[0] |= 1 << ndx;
}

typedef union
{
  // members are volatile because both producer and consumer operate it,
  // and production requires 2 critical sections,
  // as a result, consuemr thread can preempt between them
  struct
  {
    // we use 16-bbit so the two can be set atomically with an i32 value
    volatile int16_t newNdx;
    volatile int16_t oldNdx;
  };
  volatile int32_t i32ForAtomicAccess;
} _readyUnit_t;

typedef struct _WayCB_t
{
  int32_t bwNdx;
  int32_t pdNdx;
  _readyUnit_t ready;
  int32_t cnNdx;
  // some producer is producing data, 
  // in this case, it must call AsyncProduce API again to notify the completion
  uint32_t byteProducing;
}WayCB_t;

#pragma pack(1)
typedef struct _tagUotodateEaterCrowdPool
{
  char* pData;
  volatile uint32_t bmFree;
  volatile uint32_t bmWayReady;
  size_t bkSize;
  uint32_t bkCnt;
  uint32_t wayCnt;
  WayCB_t* wayAry;
} LLBP_t;

typedef struct _tagUotodateEaterCrowdPoolForDbg
{
  LLBP_t dObj;
  WayCB_t wayAry[16];
} UECP4Dbg_t;

#pragma pack()

UECP4Dbg_t* g_pDbgObj;

LLBP_Handle_t
LLBP_Create(char wayCnt,
  uint32_t consumerThreadCnt,
  uint32_t blockCnt,
  uint32_t blockSize,
  char* pMem,
  size_t memSize)
{
  if (blockCnt == LLBP_CALC_BLOCK_CNT) {
    blockCnt = wayCnt * 2 + consumerThreadCnt;
    if (blockCnt > 32)
      blockCnt = 32;
  }
  size_t wayCBSize = sizeof(WayCB_t);
  if (wayCBSize != 16) {
    // debug
    blockCnt = blockCnt;
  }
  uint32_t uecpSize = sizeof(LLBP_t);
  uint32_t wayArySize = wayCnt * sizeof(WayCB_t);
  uint32_t ctrlBlockSize = uecpSize + wayArySize;
  uint32_t alignOverhead = 0;
  uint32_t unaligned = (uint32_t)pMem & (LLBP_CFG_ALIGN - 1);
  if (unaligned != 0)
    alignOverhead = LLBP_CFG_ALIGN - unaligned;

  pMem = (char*)((uint32_t)pMem + alignOverhead);
  uint32_t requiredSize = ctrlBlockSize + blockSize * blockCnt + alignOverhead;
  if (memSize < requiredSize)
    return NULL;
  memset(pMem, -1, ctrlBlockSize);
  LLBP_t* pObj = (LLBP_t*)pMem;
  pObj->pData = pMem + ctrlBlockSize;
  pObj->bkSize = blockSize;
  if (blockCnt == 32)
    pObj->bmFree = (uint32_t)-1;
  else
    pObj->bmFree = (1 << blockCnt) - 1;
  pObj->bmWayReady = 0;
  pObj->bkCnt = blockCnt, pObj->wayCnt = wayCnt;

  uint32_t dbgSize = sizeof(UECP4Dbg_t);
  uint32_t realSize = ctrlBlockSize;

  UECP4Dbg_t* pObjDbg = (UECP4Dbg_t*)pMem;
  pObj->wayAry = (WayCB_t*)((int32_t)pMem + uecpSize);
  for (int i = 0; i < wayCnt; i++) {
      pObj->wayAry[i].byteProducing = 0;
      pObj->wayAry[i].bwNdx = blockSize;
  }

  g_pDbgObj = (UECP4Dbg_t*)pObj;
  return (LLBP_Handle_t*)pObj;
}

int LLBP_AsyncProduce(LLBP_Handle_t hLLBP,
  uint32_t wayNdx,
  size_t byteToProduce, size_t* pByteCanProduce,
  char** ppPdDst)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  int ret = LLBP_OK;

  WayCB_t* pWay = pObj->wayAry + wayNdx;
  _readyUnit_t* pRdy = &pWay->ready;
  int32_t bkNdx = pWay->pdNdx;
  int32_t bwNdx = pWay->bwNdx;
  if (pWay->byteProducing) {
      if (bwNdx == pObj->bkSize) {
          LLBP_MUTEX_TAKE();
          pRdy->oldNdx = pRdy->newNdx;
          pRdy->newNdx = (int16_t)pWay->pdNdx;
          pObj->bmWayReady |= 1 << pWay->pdNdx;
          LLBP_MUTEX_GIVE();
          pWay->pdNdx = -1;
      }
      else {
          pWay->bwNdx = bwNdx;
      }
      pWay->byteProducing = 0;
  }

  if (ppPdDst == NULL)
      return 0;
  char* pDat = NULL;
  ppPdDst[0] = NULL;
  pWay->byteProducing = byteToProduce;
  if (bwNdx == pObj->bkSize) {
    bwNdx = 0;
    LLBP_MUTEX_TAKE();
    // cancel volatile overhead by local copies
    int32_t newNdx = pRdy->newNdx;
    int32_t oldNdx = pRdy->oldNdx;
    if (newNdx != -1 && oldNdx != -1) {
      // this producer has two pending produced blocks, overwrite the old one
      bkNdx = oldNdx;
      pRdy->oldNdx = -1;
    }
    else {
      // there is at most one produced block, if so, it MUST be save in newNdx
      if (pObj->bmFree == 0) {
        // replace new block or take an empty one, we'll check later.
#if defined(LLBP_ALLOW_REPLACE_NEW)
        bkNdx = newNdx;
        pRdy->newNdx = -1;
#endif
      }
    }
    if (bkNdx == -1) {
      // We failed to get a victim, must try to take a free block
      bkNdx = TakeFrom32BitBM(&pObj->bmFree);
    }
    LLBP_MUTEX_GIVE();
    if (bkNdx >= 0) {
      // now that we've taken a new block, reset the progress and record to
      // producing array      
      pWay->bwNdx = byteToProduce + byteToProduce%4, pWay->pdNdx = bkNdx;
    }
    else {
      // all blocks are in use by other way(s) under producing, or under consuming
      #if defined(LLBP_DEBUG_ON_NO_FREE_BLOCK)
      UserOnNoFreeBlock();
      #endif
      ret = LLBP_ERROR_NO_FREE_BLOCK;

      return ret;
    }
  }
  else {
      pWay->bwNdx += byteToProduce + byteToProduce%4;
  }
  pWay->pdNdx = bkNdx;
  pDat = pObj->pData + pObj->bkSize * bkNdx + bwNdx;
  ppPdDst[0] = pDat;
  return ret;
}

int
LLBP_Produce(LLBP_Handle_t hLLBP,
  uint32_t wayNdx,
  size_t byteToPd,
  const char* pcSrc)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  char* pDat;
  int ret = LLBP_AsyncProduce(pObj, wayNdx, pObj->bkSize, NULL, &pDat);
  if (ret < 0)
  {
	  PRINTF("~");
	  return 0;
  }
  uint32_t *buf_size = (uint32_t *)pDat;
  *buf_size = byteToPd;
  pDat = (char *)(((uint32_t)(pDat) + ADDR_OFFSET-1)&(0xffffffC0));

  memcpy(pDat + ADDR_OFFSET, pcSrc, byteToPd);
  // notify our production is completed, and do NOT continue produce
  LLBP_AsyncProduce(pObj, wayNdx, 0, NULL, NULL);
  //PRINTF("Produce 0x%x-0x%x %d\r\n",pDat + ADDR_OFFSET,buf_size,*buf_size);
  return byteToPd;
}

char*
LLBP_AsyncBeginConsume(LLBP_Handle_t hLLBP, int32_t wayNdx, uint32_t isWantOld)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  WayCB_t* pWay = pObj->wayAry + wayNdx;
  _readyUnit_t* pRdy = &pWay->ready;
  int16_t bkNdx = -1;

  LLBP_MUTEX_TAKE();
  // cancel volatile overhead by local copies
  int32_t newNdx = pRdy->newNdx;
  int32_t oldNdx = pRdy->oldNdx;
  if (newNdx != -1) {
    if (isWantOld) {
      if (oldNdx != -1) {
        bkNdx = oldNdx;
        pRdy->oldNdx = -1;
      }
      else {
        bkNdx = newNdx;
        pRdy->newNdx = -1;
      }
    }
    else {
      bkNdx = newNdx;
      pRdy->newNdx = oldNdx;
      pRdy->oldNdx = -1;
    }
#if defined(LLBP_DEBUG_CHECK_ASYNC_BEGIN_CONSUME)
    UserCheckOnAsyncConsume(newNdx, oldNdx, pObj->pData);
#endif

    if (pRdy->i32ForAtomicAccess == -1)
      pObj->bmWayReady &= ~(1 << wayNdx);
  }
  LLBP_MUTEX_GIVE();
  if (bkNdx == -1)
    return NULL;
  pWay->cnNdx = bkNdx;
  char* pDat = pObj->pData + pObj->bkSize * bkNdx;
  return pDat;
}

void
LLBP_AsyncCompleteConsume(LLBP_Handle_t hLLBP, int32_t wayNdx)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  WayCB_t* pWay = pObj->wayAry + wayNdx;
  uint32_t bkNdx = pWay->cnNdx;
  pWay->cnNdx = -1;
  LLBP_MUTEX_TAKE();
  GiveTo32BitBM(&pObj->bmFree, bkNdx);
  // pObj->bmFree |= 1 << bkNdx;
  LLBP_MUTEX_GIVE();
}

int
LLBP_Consume(LLBP_Handle_t hLLBP,
  int32_t wayNdx,
  uint32_t isWantOld,
  char* pNULLorBuf,
  pfnConsume_t pNULLorFnConsume)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  char* pDat = LLBP_AsyncBeginConsume(pObj, wayNdx, isWantOld);
  uint32_t *blk_cnt = (uint32_t *)pDat;


  if (pDat == NULL)
    return -1;

  pDat = (char *)(((uint32_t)(pDat) + ADDR_OFFSET-1)&(0xffffffC0));



  if (pNULLorFnConsume)
    pNULLorFnConsume(pDat + ADDR_OFFSET, *blk_cnt);
  if (pNULLorBuf)
    memcpy(pNULLorBuf, pDat + ADDR_OFFSET, *blk_cnt);

  LLBP_AsyncCompleteConsume(pObj, wayNdx);

  return 0;
}

uint32_t
LLBP_AdvAPI_SingleCallerThread_ScanAndConsume(LLBP_Handle_t hLLBP, pfnConsume_t pfnConsume)
{
  LLBP_t* pObj = (LLBP_t*)hLLBP;
  uint32_t consumerThreadCnt = 0;
  uint32_t bmWayReady = pObj->bmWayReady;
  while (bmWayReady) {
    int32_t wayNdx = TakeFrom32BitBM(&bmWayReady);
    int32_t err;
    err = LLBP_Consume(pObj, wayNdx, 0, NULL, pfnConsume);
    if (err >= 0)
      consumerThreadCnt++;
  }
  return consumerThreadCnt;
}
