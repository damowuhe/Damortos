/**
 * @file    dm_heap.h
 * @brief   DamoOS 动态内存管理 API
 * @author  Damo
 * @note    参考 FreeRTOS heap_4.c (最佳适配 + 相邻块合并)
 */

#ifndef __DM_HEAP_H__
#define __DM_HEAP_H__

#include "dm_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DM_USING_HEAP

/*===========================================================================
 * 堆管理 API
 *===========================================================================*/

/**
 * @brief 初始化堆
 *
 * @param heap_start 堆起始地址
 * @param heap_size  堆大小 (字节)
 *
 * @note 此函数在 dm_init() 中自动调用, 用户通常不需要手动调用
 */
void DamoHeapInit(void *heap_start, dm_size_t heap_size);

/**
 * @brief 分配内存 (线程安全)
 *
 * @param size 请求的字节数
 * @return 分配的内存指针, 失败返回 NULL
 */
void *DamoMalloc(dm_size_t size);

/**
 * @brief 释放内存 (线程安全)
 *
 * @param ptr DamoMalloc() 返回的指针
 */
void DamoFree(void *ptr);

/**
 * @brief 重新分配内存 (线程安全)
 *
 * @param ptr  原始指针 (可为 NULL, 此时行为等同于 DamoMalloc)
 * @param size 新的字节数
 * @return 重新分配的内存指针, 失败返回 NULL
 */
void *DamoRealloc(void *ptr, dm_size_t size);

/**
 * @brief 获取堆空闲大小
 *
 * @return 空闲字节数
 */
dm_size_t DamoHeapFreeSize(void);

/**
 * @brief 获取堆已用大小
 *
 * @return 已用字节数
 */
dm_size_t DamoHeapUsedSize(void);

#endif /* DM_USING_HEAP */

#ifdef __cplusplus
}
#endif

#endif /* __DM_HEAP_H__ */
