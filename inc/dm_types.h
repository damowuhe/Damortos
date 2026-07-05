/**
 * @file    dm_types.h
 * @brief   DamoOS 基础类型和宏定义
 * @author  Damo
 * @note    参考 FreeRTOS projdefs.h 和 RT-Thread rtdef.h
 */

#ifndef __DM_TYPES_H__
#define __DM_TYPES_H__

#include "dm_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * 编译器适配
 *===========================================================================*/

#if defined(__GNUC__)
    #define DM_SECTION(x)       __attribute__((section(x)))
    #define DM_USED             __attribute__((used))
    #define DM_ALIGN(n)         __attribute__((aligned(n)))
    #define DM_WEAK             __attribute__((weak))
    #define dm_inline           static __inline
    #define DM_FORCE_INLINE     __attribute__((always_inline)) static __inline

#elif defined(__CC_ARM) || defined(__ARMCC_VERSION)
    #define DM_SECTION(x)       __attribute__((section(x)))
    #define DM_USED             __attribute__((used))
    #define DM_ALIGN(n)         __attribute__((aligned(n)))
    #define DM_WEAK             __attribute__((weak))
    #define dm_inline           static __inline
    #define DM_FORCE_INLINE     static __inline

#elif defined(__IAR_SYSTEMS_ICC__)
    #define DM_SECTION(x)       @ x
    #define DM_USED             __root
    #define DM_ALIGN(n)         _Pragma("data_alignment=n")
    #define DM_WEAK             __weak
    #define dm_inline           static inline
    #define DM_FORCE_INLINE     static inline

#else
    #define DM_SECTION(x)
    #define DM_USED
    #define DM_ALIGN(n)
    #define DM_WEAK
    #define dm_inline           static inline
    #define DM_FORCE_INLINE     static inline
#endif

/*===========================================================================
 * 基础数据类型
 *===========================================================================*/

/* 通用整数类型 */
typedef signed char             dm_int8_t;
typedef signed short            dm_int16_t;
typedef signed int              dm_int32_t;
typedef unsigned char           dm_uint8_t;
typedef unsigned short          dm_uint16_t;
typedef unsigned int            dm_uint32_t;

/* CPU 位宽相关类型 */
typedef unsigned int            dm_size_t;
typedef int                     dm_base_t;
typedef unsigned int            dm_ubase_t;

/* 内核专用类型 */
typedef dm_base_t               dm_err_t;       /* 错误码 */
typedef dm_uint32_t             dm_tick_t;      /* 节拍计数 */
typedef dm_uint32_t             dm_timer_t;     /* 定时器超时值 */
typedef dm_ubase_t              dm_stack_t;     /* 栈元素类型 */

/*===========================================================================
 * 布尔和空指针
 *===========================================================================*/

#define DM_TRUE                 1
#define DM_FALSE                0
#define DM_NULL                 ((void *)0)

typedef dm_int32_t              dm_bool_t;

/*===========================================================================
 * 错误码 (参考 RT-Thread rtdef.h)
 *===========================================================================*/

#define DM_EOK                  0       /* 无错误 */
#define DM_ERROR                1       /* 通用错误 */
#define DM_ETIMEOUT             2       /* 超时 */
#define DM_EFULL                3       /* 资源已满 */
#define DM_EEMPTY               4       /* 资源为空 */
#define DM_ENOMEM               5       /* 内存不足 */
#define DM_EBUSY                6       /* 资源忙 */
#define DM_EINVAL               7       /* 参数无效 */

/*===========================================================================
 * 工具宏
 *===========================================================================*/

/* 计算结构体成员偏移, 获取包含结构体指针 */
#define dm_container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - (unsigned long)(&((type *)0)->member)))

/* 向上对齐 */
#define DM_ALIGN_UP(size, align)    (((size) + (align) - 1) & ~((align) - 1))

/* 向下对齐 */
#define DM_ALIGN_DOWN(size, align)  ((size) & ~((align) - 1))

/* 数组元素个数 */
#define DM_ARRAY_SIZE(arr)          (sizeof(arr) / sizeof((arr)[0]))

/* 未使用参数消除警告 */
#define DM_UNUSED(x)                ((void)(x))

/* 最大值 / 最小值 */
#define DM_MIN(a, b)                ((a) < (b) ? (a) : (b))
#define DM_MAX(a, b)                ((a) > (b) ? (a) : (b))

/*===========================================================================
 * 超时常量
 *===========================================================================*/

#define DM_WAIT_FOREVER             ((dm_tick_t)(-1))   /* 永久等待 */
#define DM_NO_WAIT                  ((dm_tick_t)0)       /* 不等待 */

/*===========================================================================
 * 断言
 *===========================================================================*/

#ifdef DM_DEBUG
    /* 用户需要在 dm_port.h 中实现 dm_assert_handler() */
    extern void dm_assert_handler(const char *file, int line);
    #define DM_ASSERT(cond) \
        do { if (!(cond)) dm_assert_handler(__FILE__, __LINE__); } while (0)
#else
    #define DM_ASSERT(cond)         ((void)0)
#endif

/*===========================================================================
 * 内核对象类型枚举 (参考 RT-Thread rt_object_class_type)
 *===========================================================================*/

typedef enum {
    DM_Object_Class_Null        = 0x00,
    DM_Object_Class_Task        = 0x01,
    DM_Object_Class_Semaphore   = 0x02,
    DM_Object_Class_Mutex       = 0x03,
    DM_Object_Class_Timer       = 0x04,
    DM_Object_Class_Unknown     = 0x0F
} dm_object_class_t;

#ifdef __cplusplus
}
#endif

#endif /* __DM_TYPES_H__ */
