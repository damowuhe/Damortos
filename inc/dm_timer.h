/**
 * @file    dm_timer.h
 * @brief   DamoOS 软件定时器 API
 * @author  Damo
 * @note    简化版软件定时器, 回调在 SysTick ISR 中执行 (不使用独立定时器线程)
 */

#ifndef __DM_TIMER_H__
#define __DM_TIMER_H__

#include "dm_types.h"
#include "dm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DM_USING_SOFT_TIMER

/*===========================================================================
 * 定时器模式
 *===========================================================================*/

#define DM_TIMER_ONE_SHOT           0x00    /* 单次触发 */
#define DM_TIMER_PERIODIC           0x01    /* 周期触发 */

/*===========================================================================
 * 定时器结构体
 *===========================================================================*/

typedef struct dm_timer {
    dm_uint8_t  type;                   /* DM_Object_Class_Timer */
    dm_uint8_t  flag;                   /* DM_TIMER_ONE_SHOT / DM_TIMER_PERIODIC */
    dm_uint8_t  state;                  /* 0=停止, 1=运行 */
    dm_uint8_t  reserved;

    void      (*callback)(void *param); /* 超时回调函数 */
    void       *parameter;              /* 回调参数 */

    dm_tick_t   init_tick;              /* 初始超时值 */
    dm_tick_t   timeout_tick;           /* 绝对超时时间 (系统 tick) */

    dm_list_t   node;                   /* 定时器链表节点 */
} dm_timer_t;

/*===========================================================================
 * 定时器 API
 *===========================================================================*/

/**
 * @brief 初始化静态定时器
 *
 * @param timer     定时器控制块 (用户提供)
 * @param name      名字 (调试用, 可 NULL)
 * @param callback  超时回调 (在 SysTick ISR 中执行!)
 * @param parameter 回调参数
 * @param ticks     超时时间 (tick)
 * @param flag      DM_TIMER_ONE_SHOT 或 DM_TIMER_PERIODIC
 *
 * @return DM_EOK 成功
 *
 * @note 回调在 ISR 中执行, 需保持短小精悍
 */
dm_err_t DamoTimerInit(dm_timer_t  *timer,
                       const char  *name,
                       void       (*callback)(void *parameter),
                       void        *parameter,
                       dm_tick_t    ticks,
                       dm_uint8_t   flag);

/**
 * @brief 启动定时器
 *
 * @param timer 定时器
 * @return DM_EOK 成功
 */
dm_err_t DamoTimerStart(dm_timer_t *timer);

/**
 * @brief 停止定时器
 *
 * @param timer 定时器
 * @return DM_EOK 成功
 */
dm_err_t DamoTimerStop(dm_timer_t *timer);

/**
 * @brief 重启定时器 (改变周期+启动)
 *
 * @param timer 定时器
 * @param ticks 新的超时值
 * @return DM_EOK 成功
 */
dm_err_t DamoTimerReset(dm_timer_t *timer, dm_tick_t ticks);

/**
 * @brief 删除定时器
 *
 * @param timer 定时器
 * @return DM_EOK 成功
 */
dm_err_t DamoTimerDelete(dm_timer_t *timer);

/**
 * @brief 检查定时器是否在运行
 *
 * @param timer 定时器
 * @return DM_TRUE=运行中
 */
dm_bool_t DamoTimerIsActive(dm_timer_t *timer);

/*===========================================================================
 * 内部使用
 *===========================================================================*/

/* 初始化定时器系统 (在 dm_init 中调用) */
void dm_timer_init(void);

/* 检查并处理定时器 (在 SysTick ISR 中调用) */
void dm_timer_check(void);

/* 启动定时器调度 (在调度器启动时调用) */
void dm_timer_schedule_start(void);

#endif /* DM_USING_SOFT_TIMER */

#ifdef __cplusplus
}
#endif

#endif /* __DM_TIMER_H__ */
