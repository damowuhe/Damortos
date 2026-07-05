/**
 * @file    dm_task.h
 * @brief   DamoOS 任务管理 API
 * @author  Damo
 * @note    参考 FreeRTOS task.h 和 RT-Thread rtthread.h
 */

#ifndef __DM_TASK_H__
#define __DM_TASK_H__

#include "dm_types.h"
#include "dm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * 任务状态定义
 *===========================================================================*/

#define DM_TASK_INIT                0x00    /* 初始化 */
#define DM_TASK_READY               0x01    /* 就绪 */
#define DM_TASK_RUNNING             0x02    /* 运行中 */
#define DM_TASK_SUSPEND             0x03    /* 挂起 (阻塞) */
#define DM_TASK_CLOSE               0x04    /* 关闭 (等待回收) */

/*===========================================================================
 * 任务控制命令
 *===========================================================================*/

#define DM_TASK_CTRL_START          0x00
#define DM_TASK_CTRL_CLOSE          0x01
#define DM_TASK_CTRL_PRIORITY       0x02

/*===========================================================================
 * 任务控制块 (TCB)
 *
 * 关键设计:
 *   1. sp 必须是第一个成员! PendSV 汇编代码直接通过偏移 0 访问
 *   2. 参考 FreeRTOS TCB 的紧凑布局和 RT-Thread 的链表嵌入
 *===========================================================================*/

typedef struct dm_task {
    /* ---- 第一个成员, 不可移动 ---- */
    dm_stack_t     *sp;                   /* 当前栈指针 (PendSV 直接访问) */

    /* ---- 基本属性 ---- */
#if DM_NAME_MAX > 0
    char            name[DM_NAME_MAX];    /* 任务名 (调试用) */
#endif
    dm_uint8_t      type;                 /* 对象类型 (DM_Object_Class_Task) */
    dm_uint8_t      state;                /* 任务状态 */
    dm_uint8_t      priority;             /* 当前优先级 */
    dm_uint8_t      base_priority;        /* 原始优先级 (优先级继承时恢复) */

    /* ---- 栈信息 ---- */
    void           *entry;                /* 入口函数 */
    void           *parameter;            /* 参数 */
    dm_stack_t     *stack_start;          /* 栈起始地址 */
    dm_uint32_t     stack_size;           /* 栈大小 (字) */

    /* ---- 调度信息 ---- */
    dm_uint32_t     priority_mask;        /* 优先级位图掩码: 1 << priority */
    dm_tick_t       init_tick;            /* 时间片初始值 */
    dm_tick_t       remaining_tick;       /* 剩余时间片 */
    dm_err_t        error;                /* 错误码 */

    /* ---- 链表节点 (嵌入到就绪/阻塞队列) ---- */
    dm_list_t       node;                 /* 主链表节点 (就绪队列或等待队列) */

    /* ---- 超时相关 (每个任务内嵌, 不需要单独分配定时器) ---- */
    dm_list_t       delay_node;           /* 延时链表节点 */
    dm_tick_t       wakeup_tick;          /* 唤醒时间 (0=未使用) */

    /* ---- 任务通知 (零内存开销 IPC, FreeRTOS 精髓) ---- */
#if DM_USING_TASK_NOTIFY
    dm_uint32_t     notify_value;         /* 通知值 */
    dm_uint8_t      notify_state;         /* 通知状态: 0=空闲, 1=等待, 2=已通知 */
#endif

    /* ---- 信号支持 ---- */
#if DM_USING_TASK_NOTIFY
    dm_uint8_t      notify_clear_count;   /* Signal 等待计数 */
#endif

    /* ---- 退出处理 ---- */
    void          (*cleanup)(struct dm_task *task);  /* 退出回调 */

    /* ---- 用户数据 ---- */
    dm_ubase_t      user_data;            /* 用户自定义数据 */
} dm_task_t;

/* task 句柄类型 */
typedef dm_task_t *DamoTaskHandle_t;

/* 任务入口函数原型 */
typedef void (*DamoTaskFunction_t)(void *parameter);

/*===========================================================================
 * 任务管理 API
 *===========================================================================*/

/**
 * @brief 初始化一个静态任务 (不使用动态内存)
 *
 * @param task        任务控制块指针 (用户提供)
 * @param name        任务名 (调试用, 可 NULL)
 * @param entry       入口函数
 * @param parameter   参数
 * @param stack_start 栈起始地址
 * @param stack_size  栈大小 (字)
 * @param priority    优先级 (0 最低)
 *
 * @return DM_EOK 成功, 其他失败
 *
 * @note 任务不会自动启动, 需调用 DamoTaskStartup()
 */
dm_err_t DamoTaskInit(dm_task_t        *task,
                      const char       *name,
                      DamoTaskFunction_t entry,
                      void             *parameter,
                      dm_stack_t       *stack_start,
                      dm_uint32_t       stack_size,
                      dm_uint8_t        priority);

/**
 * @brief 启动一个任务 (使其就绪)
 *
 * @param task 任务控制块指针
 * @return DM_EOK 成功, 其他失败
 */
dm_err_t DamoTaskStartup(dm_task_t *task);

/**
 * @brief 挂起当前任务
 *
 * @param task 要挂起的任务 (必须是 dm_task_self())
 * @return DM_EOK 成功
 *
 * @note 只能挂起自己, 不能挂起其他任务
 */
dm_err_t DamoTaskSuspend(dm_task_t *task);

/**
 * @brief 恢复一个挂起的任务
 *
 * @param task 要恢复的任务
 * @return DM_EOK 成功
 */
dm_err_t DamoTaskResume(dm_task_t *task);

/**
 * @brief 延时 (以 tick 为单位)
 *
 * @param ticks 延时长度
 * @return DM_EOK 成功
 *
 * @note 将当前任务阻塞指定 ticks, 然后切换到其他任务
 */
dm_err_t DamoTaskDelay(dm_tick_t ticks);

/**
 * @brief 毫秒延时
 *
 * @param ms 毫秒数
 * @return DM_EOK 成功
 */
dm_err_t DamoTaskDelayMs(dm_uint32_t ms);

/**
 * @brief 主动让出 CPU
 *
 * @return DM_EOK 成功
 *
 * @note 如果有同优先级任务就绪, 切换到它们; 否则继续运行
 */
dm_err_t DamoTaskYield(void);

/**
 * @brief 删除当前任务
 *
 * @param task 要删除的任务 (必须是 dm_task_self())
 * @return 不会返回
 *
 * @note 任务进入 CLOSE 状态, 由空闲任务回收
 */
dm_err_t DamoTaskDelete(dm_task_t *task);

/**
 * @brief 设置任务优先级
 *
 * @param task     任务控制块
 * @param priority 新优先级
 * @return DM_EOK 成功
 */
dm_err_t DamoTaskPrioritySet(dm_task_t *task, dm_uint8_t priority);

/**
 * @brief 获取任务优先级
 *
 * @param task 任务控制块
 * @return 当前优先级
 */
dm_uint8_t DamoTaskPriorityGet(dm_task_t *task);

/**
 * @brief 获取当前任务控制块
 *
 * @return 当前任务指针
 */
dm_task_t *DamoTaskSelf(void);

/**
 * @brief 获取任务名
 *
 * @param task 任务控制块
 * @return 任务名字符串
 */
const char *DamoTaskGetName(dm_task_t *task);

#ifdef __cplusplus
}
#endif

#endif /* __DM_TASK_H__ */
