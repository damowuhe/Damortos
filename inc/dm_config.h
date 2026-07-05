/**
 * @file    dm_config.h
 * @brief   DamoOS 内核配置文件
 * @author  Damo
 * @note    所有可配置项集中在此文件，参考 FreeRTOSConfig.h 和 rtconfig.h
 */

#ifndef __DM_CONFIG_H__
#define __DM_CONFIG_H__

/*===========================================================================
 * 系统基础配置
 *===========================================================================*/

/* 最大优先级数 (8~32, 默认32)
 * 优先级值越小优先级越低, 0 = 空闲任务优先级 */
#define DM_PRIORITY_MAX             32

/* 系统时钟节拍频率 (Hz), 默认 1000 = 1ms/tick */
#define DM_TICK_PER_SECOND          1000

/* 任务名最大长度 (设为 0 则完全去掉名字, 省 RAM) */
#define DM_NAME_MAX                 8

/* 栈对齐字节数 (Cortex-M 需要 8 字节对齐) */
#define DM_ALIGN_SIZE               8

/*===========================================================================
 * 调度配置
 *===========================================================================*/

/* 抢占式调度: 1=抢占式, 0=协作式 */
#define DM_USING_PREEMPTION         1

/* 同优先级时间片轮转: 1=开启 */
#define DM_USING_TIME_SLICE         1

/* 时间片长度 (tick数), 仅当 DM_USING_TIME_SLICE=1 时有效 */
#define DM_TIME_SLICE_TICKS         10

/*===========================================================================
 * 功能裁剪 (1=启用, 0=禁用)
 *===========================================================================*/

/* 信号量 */
#define DM_USING_SEMAPHORE          1

/* 互斥量 (带优先级继承) */
#define DM_USING_MUTEX              1

/* 任务通知 (零内存开销轻量IPC) */
#define DM_USING_TASK_NOTIFY        1

/* 软件定时器 */
#define DM_USING_SOFT_TIMER         1

/* 动态内存堆 */
#define DM_USING_HEAP               1

/* 空闲任务钩子 */
#define DM_USING_IDLE_HOOK          0

/* 栈溢出检查 */
#define DM_USING_STACK_CHECK        0

/*===========================================================================
 * 硬件相关配置
 *===========================================================================*/

/* 栈增长方向: -1=向下增长 (Cortex-M), 1=向上增长 */
#define DM_STACK_GROWTH             (-1)

/* 最小任务栈大小 (单位: 字, 即4字节) */
#define DM_MIN_STACK_SIZE           64

/* 空闲任务栈大小 (单位: 字) */
#define DM_IDLE_STACK_SIZE          128

/* 定时器任务栈大小 (单位: 字), 仅当 DM_USING_SOFT_TIMER=1 */
#define DM_TIMER_TASK_STACK_SIZE    256

/* 定时器任务优先级 */
#define DM_TIMER_TASK_PRIORITY      0

/* 堆大小 (字节), 仅当 DM_USING_HEAP=1 */
#define DM_HEAP_SIZE                4096

/*===========================================================================
 * 内核内部配置 (一般不需要修改)
 *===========================================================================*/

/* 调度器锁最大嵌套深度 */
#define DM_SCHED_LOCK_MAX_NEST      65535

/* 定时器消息队列大小 */
#define DM_TIMER_QUEUE_SIZE         8

#endif /* __DM_CONFIG_H__ */
