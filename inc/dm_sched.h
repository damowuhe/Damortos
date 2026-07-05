/**
 * @file    dm_sched.h
 * @brief   DamoOS 调度器 API
 * @author  Damo
 * @note    参考 FreeRTOS tasks.c 和 RT-Thread scheduler.c
 *
 * 调度算法: O(1) 位图优先级调度
 *   - 使用 32 位位图 (dm_priority_group) 表示哪些优先级有就绪任务
 *   - 通过 Cortex-M CLZ 指令 (或软件 __builtin_ctz) 快速找到最高优先级
 *   - 同优先级使用时间片轮转 (FIFO 链表)
 */

#ifndef __DM_SCHED_H__
#define __DM_SCHED_H__

#include "dm_types.h"
#include "dm_list.h"
#include "dm_task.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * 全局变量声明
 *===========================================================================*/

/* 就绪队列: 每个优先级一个链表 */
extern dm_list_t dm_ready_queue[DM_PRIORITY_MAX];

/* 优先级位图: bit N = 1 表示优先级 N 有就绪任务 */
extern dm_uint32_t dm_priority_group;

/* 当前运行的任务 */
extern dm_task_t *dm_current_task;

/* 当前最高优先级 */
extern dm_uint8_t dm_current_priority;

/* 系统 tick 计数 */
extern dm_tick_t dm_sys_tick;

/* 延时链表头 (按唤醒时间排序的任务链表) */
extern dm_list_t dm_delay_list;

/*===========================================================================
 * 调度器 API
 *===========================================================================*/

/**
 * @brief 初始化调度器
 *
 * @note 在创建任务后、启动调度器前调用
 */
void dm_scheduler_init(void);

/**
 * @brief 启动调度器 (永不返回)
 *
 * @note 选择最高优先级就绪任务并切换过去, 之后的调度由 SysTick 和 PendSV 驱动
 */
void dm_scheduler_start(void);

/**
 * @brief 执行一次调度
 *
 * @note 通常在退出临界区或 ISR 退出时调用
 */
void dm_schedule(void);

/**
 * @brief 将任务插入就绪队列
 *
 * @param task 要插入的任务
 */
void dm_sched_insert(dm_task_t *task);

/**
 * @brief 从就绪队列移除任务
 *
 * @param task 要移除的任务
 */
void dm_sched_remove(dm_task_t *task);

/**
 * @brief 进入临界区 (禁止调度 + 关中断)
 */
void dm_enter_critical(void);

/**
 * @brief 退出临界区 (恢复调度 + 开中断)
 */
void dm_exit_critical(void);

/**
 * @brief 获取系统 tick 计数
 *
 * @return 当前 tick 值
 */
dm_tick_t DamoKernelTick(void);

/**
 * @brief Tick 增加处理 (在 SysTick 中断中调用)
 */
void dm_tick_increase(void);

/**
 * @brief 延时链表处理 (在 SysTick 中调用)
 */
void dm_delay_check(void);

/**
 * @brief 获取 PendSV C 处理函数 (在 PendSV 汇编中调用)
 */
void dm_pendsv_handler_c(void);

/**
 * @brief 获取当前调度器锁状态
 *
 * @return 0=未锁定, >0=锁定深度
 */
dm_int16_t dm_sched_lock_level(void);

#ifdef __cplusplus
}
#endif

#endif /* __DM_SCHED_H__ */
