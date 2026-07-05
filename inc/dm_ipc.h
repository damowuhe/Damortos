/**
 * @file    dm_ipc.h
 * @brief   DamoOS IPC 机制 API (信号量 / 互斥量 / 任务通知)
 * @author  Damo
 * @note    参考 FreeRTOS queue.h/semphr.h 和 RT-Thread ipc.c
 *
 * 设计理念:
 *   - 扁平结构, 无对象继承体系 (不同于 RT-Thread 的 rt_object → rt_ipc_object)
 *   - 信号量和互斥量各自独立定义, 简单直接
 *   - 任务通知是零额外内存开销的轻量 IPC (FreeRTOS 核心精髓)
 */

#ifndef __DM_IPC_H__
#define __DM_IPC_H__

#include "dm_types.h"
#include "dm_list.h"
#include "dm_task.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * IPC 通用
 *===========================================================================*/

/* 等待方式: FIFO 还是优先级 */
#define DM_IPC_FLAG_FIFO        0x00
#define DM_IPC_FLAG_PRIO        0x01

/*===========================================================================
 * 信号量 (Counting Semaphore)
 *===========================================================================*/

#if DM_USING_SEMAPHORE

typedef struct dm_semaphore {
    dm_uint8_t  type;               /* DM_Object_Class_Semaphore */
    dm_uint8_t  flag;               /* DM_IPC_FLAG_FIFO 或 DM_IPC_FLAG_PRIO */
    dm_uint16_t value;              /* 当前计数值 */
    dm_uint16_t max_value;          /* 最大计数值 */
    dm_list_t   suspend_list;       /* 等待此信号量的任务链表 */
} dm_sem_t;

/**
 * @brief 初始化静态信号量
 *
 * @param sem       信号量控制块 (用户提供)
 * @param name      名字 (调试用, 可 NULL)
 * @param value     初始计数值
 * @param max_value 最大计数值
 * @param flag      等待方式: DM_IPC_FLAG_FIFO 或 DM_IPC_FLAG_PRIO
 *
 * @return DM_EOK 成功
 */
dm_err_t DamoSemInit(dm_sem_t    *sem,
                     const char  *name,
                     dm_uint16_t  value,
                     dm_uint16_t  max_value,
                     dm_uint8_t   flag);

/**
 * @brief 获取信号量 (P 操作)
 *
 * @param sem     信号量
 * @param timeout 超时 (tick), DM_WAIT_FOREVER=永久等待, DM_NO_WAIT=不等待
 *
 * @return DM_EOK 成功, DM_ETIMEOUT 超时, DM_EEMPTY 资源不可用(非阻塞时)
 */
dm_err_t DamoSemTake(dm_sem_t *sem, dm_tick_t timeout);

/**
 * @brief 释放信号量 (V 操作)
 *
 * @param sem 信号量
 * @return DM_EOK 成功, DM_EFULL 信号量已满
 */
dm_err_t DamoSemGive(dm_sem_t *sem);

/**
 * @brief 从 ISR 中释放信号量
 *
 * @param sem 信号量
 * @return DM_EOK 成功, DM_EFULL 信号量已满
 */
dm_err_t DamoSemGiveFromISR(dm_sem_t *sem);

/**
 * @brief 删除信号量
 *
 * @param sem 信号量
 * @return DM_EOK 成功
 */
dm_err_t DamoSemDelete(dm_sem_t *sem);

/**
 * @brief 获取信号量当前值
 *
 * @param sem 信号量
 * @return 当前计数值
 */
dm_uint16_t DamoSemGetValue(dm_sem_t *sem);

#endif /* DM_USING_SEMAPHORE */

/*===========================================================================
 * 互斥量 (Mutex with Priority Inheritance)
 *===========================================================================*/

#if DM_USING_MUTEX

typedef struct dm_mutex {
    dm_uint8_t  type;               /* DM_Object_Class_Mutex */
    dm_uint8_t  flag;               /* DM_IPC_FLAG_PRIO (互斥量强制优先级等待) */
    dm_uint8_t  value;              /* 0=锁定, 1=可用 */
    dm_uint8_t  hold;               /* 持有计数 (支持递归锁) */
    dm_uint8_t  original_priority;  /* 持有者原始优先级 (优先级继承恢复) */
    dm_task_t  *owner;              /* 当前持有者 */
    dm_list_t   suspend_list;       /* 等待此互斥量的任务链表 */
} dm_mutex_t;

/**
 * @brief 初始化静态互斥量
 *
 * @param mutex 互斥量控制块 (用户提供)
 * @param name  名字 (调试用, 可 NULL)
 * @param flag  等待方式: DM_IPC_FLAG_PRIO (推荐, 防止优先级反转)
 *
 * @return DM_EOK 成功
 */
dm_err_t DamoMutexInit(dm_mutex_t  *mutex,
                       const char  *name,
                       dm_uint8_t   flag);

/**
 * @brief 获取互斥量 (Lock)
 *
 * @param mutex   互斥量
 * @param timeout 超时 (tick)
 *
 * @return DM_EOK 成功, DM_ETIMEOUT 超时
 *
 * @note 支持递归锁: 同一任务可多次获取
 */
dm_err_t DamoMutexTake(dm_mutex_t *mutex, dm_tick_t timeout);

/**
 * @brief 释放互斥量 (Unlock)
 *
 * @param mutex 互斥量
 * @return DM_EOK 成功
 *
 * @note 只有持有者才能释放
 */
dm_err_t DamoMutexGive(dm_mutex_t *mutex);

/**
 * @brief 删除互斥量
 *
 * @param mutex 互斥量
 * @return DM_EOK 成功
 */
dm_err_t DamoMutexDelete(dm_mutex_t *mutex);

/**
 * @brief 获取互斥量持有者
 *
 * @param mutex 互斥量
 * @return 持有者任务指针, NULL=未被持有
 */
dm_task_t *DamoMutexGetOwner(dm_mutex_t *mutex);

#endif /* DM_USING_MUTEX */

/*===========================================================================
 * 任务通知 (Task Notification)
 *
 * 这是 FreeRTOS 最精妙的设计:
 *   - 每个任务自带一个 uint32_t 通知值, 零额外内存开销
 *   - 可替代二值信号量、事件标志、简单数据传递
 *   - 通知一个任务比信号量快约 45% (FreeRTOS 基准测试)
 *===========================================================================*/

#if DM_USING_TASK_NOTIFY

/**
 * @brief 向任务发送通知
 *
 * @param task   目标任务 (DM_NULL = 自己)
 * @param value  通知值
 * @param action 通知动作:
 *               0 = 不改变通知值 (仅唤醒)
 *               1 = 设置 bits (value 作为掩码)
 *               2 = 递增
 *               3 = 覆盖写入
 *
 * @return DM_EOK 成功
 *
 * @note 如果目标任务正在等待通知, 会被唤醒
 */
dm_err_t DamoTaskNotify(dm_task_t  *task,
                        dm_uint32_t value,
                        dm_uint8_t  action);

/**
 * @brief 从 ISR 中发送通知 (无需临界区)
 *
 * @param task   目标任务
 * @param value  通知值
 * @param action 通知动作
 *
 * @return DM_EOK 成功
 */
dm_err_t DamoTaskNotifyFromISR(dm_task_t  *task,
                               dm_uint32_t value,
                               dm_uint8_t  action);

/**
 * @brief 等待通知
 *
 * @param timeout       超时 (tick)
 * @param clear_on_exit 退出时是否清除通知值
 *
 * @return 收到的通知值, 超时返回 0
 *
 * @note 通过检查返回值是否为 0 判断超时
 *       (如果通知值可能为 0, 使用 DamoTaskNotifyClear 获取状态)
 */
dm_uint32_t DamoTaskNotifyWait(dm_tick_t timeout,
                               dm_bool_t clear_on_exit);

/**
 * @brief 清除当前任务的通知状态
 */
void DamoTaskNotifyClear(void);

#endif /* DM_USING_TASK_NOTIFY */

#ifdef __cplusplus
}
#endif

#endif /* __DM_IPC_H__ */
