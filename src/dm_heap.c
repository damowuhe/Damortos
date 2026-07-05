/**
 * @file    dm_heap.c
 * @brief   DamoOS 动态内存管理实现 (堆)
 * @author  Damo
 * @note    参考 FreeRTOS heap_4.c
 *
 * 算法: 首次适配 + 相邻空闲块合并
 *   - 分配时遍历链表找第一个足够大的空闲块
 *   - 释放时与前后空闲块合并, 减少碎片
 *   - 使用临界区保证线程安全
 */

#include "dm_kernel.h"
#include "dm_port.h"

#if DM_USING_HEAP

/*===========================================================================
 * 堆控制块
 *===========================================================================*/

/**
 * 堆块头 (每个已分配或空闲块前面都有这个头)
 */
typedef struct dm_heap_block {
    dm_size_t   size;           /* 块大小 (包括此头 + 数据), BIT0=已分配标记 */
    struct dm_heap_block *next;  /* 指向下一个空闲块 (仅空闲块使用) */
    struct dm_heap_block *prev;  /* 指向上一个空闲块 (仅空闲块使用) */
} dm_heap_block_t;

/* 空闲块标记: size 的 BIT0 = 0 表示空闲, BIT0 = 1 表示已分配 */
#define HEAP_ALLOC_BIT          ((dm_size_t)1)

/* 最小块大小 (空闲块至少要能容纳两个指针) */
#define HEAP_MIN_BLOCK_SIZE     (sizeof(dm_heap_block_t) + 8)

/*===========================================================================
 * 全局堆状态
 *===========================================================================*/

static dm_uint8_t   *dm_heap_start = DM_NULL;
static dm_size_t     dm_heap_size  = 0;
static dm_heap_block_t *dm_free_list = DM_NULL;  /* 空闲块链表头 (按地址排序) */
static dm_size_t     dm_free_bytes  = 0;

/*===========================================================================
 * 内部辅助
 *===========================================================================*/

#define heap_is_alloced(block)  ((block)->size & HEAP_ALLOC_BIT)
#define heap_block_size(block)  ((block)->size & ~HEAP_ALLOC_BIT)

static void heap_set_size(dm_heap_block_t *block, dm_size_t size)
{
    block->size = size;
}

static void heap_mark_alloced(dm_heap_block_t *block)
{
    block->size |= HEAP_ALLOC_BIT;
}

static void heap_mark_free(dm_heap_block_t *block)
{
    block->size &= ~HEAP_ALLOC_BIT;
}

/**
 * @brief 合并相邻空闲块
 */
static void heap_merge_free(dm_heap_block_t *block)
{
    dm_heap_block_t *next_block;

    /* 与下一个物理块合并 */
    next_block = (dm_heap_block_t *)((dm_uint8_t *)block + heap_block_size(block));

    if ((dm_uint8_t *)next_block < (dm_heap_start + dm_heap_size) &&
        !heap_is_alloced(next_block)) {
        /* 从空闲链表移除下一个块 */
        if (next_block->next) next_block->next->prev = next_block->prev;
        if (next_block->prev) next_block->prev->next = next_block->next;
        if (dm_free_list == next_block) dm_free_list = next_block->next;

        /* 合并 */
        heap_set_size(block, heap_block_size(block) + heap_block_size(next_block));
    }

    /* 与前一个物理块合并 */
    if (block != (dm_heap_block_t *)dm_heap_start) {
        /* 通过往回读找到前一个块 */
        dm_heap_block_t *prev_block = DM_NULL;
        dm_heap_block_t *iter = dm_free_list;

        while (iter != DM_NULL) {
            if ((dm_uint8_t *)iter + heap_block_size(iter) == (dm_uint8_t *)block) {
                prev_block = iter;
                break;
            }
            iter = iter->next;
        }

        if (prev_block != DM_NULL) {
            prev_block->next = block->next;
            if (block->next) block->next->prev = prev_block;

            heap_set_size(prev_block,
                          heap_block_size(prev_block) + heap_block_size(block));

            /* 更新当前块为合并后的块 */
            block = prev_block;
        }
    }
}

/*===========================================================================
 * 插入空闲块 (按地址排序)
 *===========================================================================*/

static void heap_insert_free(dm_heap_block_t *block)
{
    dm_heap_block_t *iter;

    /* 找到插入位置 (按地址排序) */
    if (dm_free_list == DM_NULL ||
        (dm_uint8_t *)block < (dm_uint8_t *)dm_free_list) {
        block->next = dm_free_list;
        block->prev = DM_NULL;
        if (dm_free_list) dm_free_list->prev = block;
        dm_free_list = block;
    } else {
        iter = dm_free_list;
        while (iter->next != DM_NULL &&
               (dm_uint8_t *)iter->next < (dm_uint8_t *)block) {
            iter = iter->next;
        }
        block->next = iter->next;
        block->prev = iter;
        if (iter->next) iter->next->prev = block;
        iter->next = block;
    }
}

/*===========================================================================
 * 初始化堆
 *===========================================================================*/

void DamoHeapInit(void *heap_start, dm_size_t heap_size)
{
    dm_heap_block_t *first_block;

    dm_heap_start = (dm_uint8_t *)heap_start;
    dm_heap_size  = heap_size;

    /* 创建初始大空闲块 */
    first_block = (dm_heap_block_t *)dm_heap_start;
    heap_set_size(first_block, heap_size);
    first_block->next = DM_NULL;
    first_block->prev = DM_NULL;

    dm_free_list = first_block;
    dm_free_bytes = heap_size - sizeof(dm_heap_block_t);
}

/*===========================================================================
 * 分配内存
 *===========================================================================*/

void *DamoMalloc(dm_size_t size)
{
    dm_heap_block_t *block, *best_block = DM_NULL;
    dm_size_t need_size;
    dm_base_t level;

    if (size == 0) return DM_NULL;
    if (dm_heap_start == DM_NULL) return DM_NULL;

    /* 对齐到 8 字节 */
    size = DM_ALIGN_UP(size, 8);

    /* 需要的总大小: 数据 + 块头 */
    need_size = size + sizeof(dm_heap_block_t);
    if (need_size < HEAP_MIN_BLOCK_SIZE) {
        need_size = HEAP_MIN_BLOCK_SIZE;
    }

    /* 进入临界区 */
    level = dm_hw_interrupt_disable();

    /* 首次适配: 遍历空闲链表 */
    block = dm_free_list;
    while (block != DM_NULL) {
        if (heap_block_size(block) >= need_size) {
            dm_size_t remain = heap_block_size(block) - need_size;

            /* 从空闲链表移除 */
            if (block->prev) block->prev->next = block->next;
            if (block->next) block->next->prev = block->prev;
            if (dm_free_list == block) dm_free_list = block->next;

            /* 标记为已分配 */
            heap_mark_alloced(block);

            /* 如果剩余空间足够大, 分裂出新空闲块 */
            if (remain >= HEAP_MIN_BLOCK_SIZE) {
                dm_heap_block_t *new_block;
                heap_set_size(block, need_size);

                new_block = (dm_heap_block_t *)((dm_uint8_t *)block + need_size);
                heap_set_size(new_block, remain);
                heap_insert_free(new_block);

                dm_free_bytes -= need_size;
            } else {
                dm_free_bytes -= heap_block_size(block);
            }

            dm_hw_interrupt_enable(level);

            /* 返回数据区指针 (跳过块头) */
            return (void *)((dm_uint8_t *)block + sizeof(dm_heap_block_t));
        }
        block = block->next;
    }

    dm_hw_interrupt_enable(level);
    return DM_NULL;  /* 内存不足 */
}

/*===========================================================================
 * 释放内存
 *===========================================================================*/

void DamoFree(void *ptr)
{
    dm_heap_block_t *block;
    dm_base_t level;

    if (ptr == DM_NULL) return;
    if (dm_heap_start == DM_NULL) return;

    /* 检查指针范围 */
    if ((dm_uint8_t *)ptr < dm_heap_start ||
        (dm_uint8_t *)ptr >= dm_heap_start + dm_heap_size) {
        return;  /* 无效指针, 忽略 */
    }

    /* 获取块头 */
    block = (dm_heap_block_t *)((dm_uint8_t *)ptr - sizeof(dm_heap_block_t));

    /* 检查是否已标记为分配 */
    if (!heap_is_alloced(block)) {
        return;  /* 重复释放, 忽略 */
    }

    level = dm_hw_interrupt_disable();

    /* 标记为空闲 */
    heap_mark_free(block);

    dm_free_bytes += heap_block_size(block);

    /* 插入空闲链表 (按地址排序) */
    heap_insert_free(block);

    /* 尝试合并相邻空闲块 */
    heap_merge_free(block);

    dm_hw_interrupt_enable(level);
}

/*===========================================================================
 * 重新分配内存
 *===========================================================================*/

void *DamoRealloc(void *ptr, dm_size_t size)
{
    dm_heap_block_t *block;
    dm_size_t old_size;
    void *new_ptr;

    if (ptr == DM_NULL) {
        return DamoMalloc(size);
    }

    if (size == 0) {
        DamoFree(ptr);
        return DM_NULL;
    }

    /* 获取原块大小 */
    block = (dm_heap_block_t *)((dm_uint8_t *)ptr - sizeof(dm_heap_block_t));
    old_size = heap_block_size(block) - sizeof(dm_heap_block_t);

    /* 如果新大小 <= 旧大小, 直接返回原指针 */
    if (size <= old_size) {
        return ptr;
    }

    /* 分配新内存, 复制数据, 释放旧内存 */
    new_ptr = DamoMalloc(size);
    if (new_ptr != DM_NULL) {
        dm_uint8_t *src = (dm_uint8_t *)ptr;
        dm_uint8_t *dst = (dm_uint8_t *)new_ptr;
        dm_size_t i;
        for (i = 0; i < old_size; i++) {
            dst[i] = src[i];
        }
        DamoFree(ptr);
    }

    return new_ptr;
}

/*===========================================================================
 * 堆信息查询
 *===========================================================================*/

dm_size_t DamoHeapFreeSize(void)
{
    return dm_free_bytes;
}

dm_size_t DamoHeapUsedSize(void)
{
    return dm_heap_size - dm_free_bytes;
}

#endif /* DM_USING_HEAP */
