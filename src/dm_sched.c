/**
 * @file    dm_sched.c
 * @brief   DamoOS 调度器实现
 * @author  Damo
 * @note    参考 FreeRTOS tasks.c 和 RT-Thread scheduler.c
 *
 * 核心调度算法:
 *   - 32 位位图记录哪些优先级有就绪任务
 *   - 使用 CLZ 指令 (Cortex-M) 或 __builtin_clz 快速找最高优先级
 *   - 每个优先级维护一个双向循环就绪链表
 *   - 同优先级取链表头 (FIFO 时间片轮转)
 */

#include "dm_kernel.h"
#include "dm_port.h"

/*===========================================================================
 * 全局状态
 *===========================================================================*/

/* 就绪队列 */
dm_list_t dm_ready_queue[DM_PRIORITY_MAX];

/* 优先级位图 */
dm_uint32_t dm_priority_group = 0;

/* 当前运行的任务 */
dm_task_t *dm_current_task = DM_NULL;

/* 当前最高优先级 (默认: DM_PRIORITY_MAX 表示无效) */
dm_uint8_t dm_current_priority = DM_PRIORITY_MAX;

/* 调度器锁嵌套计数 */
static dm_int16_t dm_sched_lock_nest = 0;

/* 延时链表头 (按唤醒时间排序) */
dm_list_t dm_delay_list;

/* 中断嵌套计数 */
volatile dm_uint8_t dm_interrupt_nest = 0;

/* 系统 tick 计数 */
dm_tick_t dm_sys_tick = 0;

/*===========================================================================
 * 查找最高优先级 (O(1))
 *===========================================================================*/

/**
 * @brief 找到位图中第一个置位的位 (从低位到高位 = 最高优先级)
 *
 * Cortex-M: 使用 RBIT + CLZ 硬件加速
 * 其他平台: 使用 GCC __builtin_ctz
 */
DM_FORCE_INLINE dm_uint32_t dm_find_first_bit(dm_uint32_t value)
{
#if defined(__GNUC__)
    return (dm_uint32_t)__builtin_ctz(value);
#else
    dm_uint32_t pos = 0;
    if (value == 0) return 32;  /* 无就绪任务 */
    while ((value & 1) == 0) {
        value >>= 1;
        pos++;
    }
    return pos;
#endif
}

/*===========================================================================
 * 调度器初始化
 *===========================================================================*/

void dm_scheduler_init(void)
{
    dm_uint32_t i;

    /* 初始化所有就绪队列 */
    for (i = 0; i < DM_PRIORITY_MAX; i++) {
        dm_list_init(&dm_ready_queue[i]);
    }

    /* 初始化延时链表 */
    dm_list_init(&dm_delay_list);

    /* 清除位图 */
    dm_priority_group = 0;

    /* 清除状态 */
    dm_current_task    = DM_NULL;
    dm_current_priority = DM_PRIORITY_MAX;
    dm_sched_lock_nest  = 0;
}

/*===========================================================================
 * 插入任务到就绪队列
 *===========================================================================*/

void dm_sched_insert(dm_task_t *task)
{
    dm_uint32_t prio = task->priority;

    /* 插入到对应优先级链表的尾部 (时间片 FIFO) */
    dm_list_insert_tail(&dm_ready_queue[prio], &task->node);

    /* 设置位图 */
    dm_priority_group |= task->priority_mask;

    /* 更新状态 */
    task->state = DM_TASK_READY;
}

/*===========================================================================
 * 从就绪队列移除任务
 *===========================================================================*/

void dm_sched_remove(dm_task_t *task)
{
    dm_uint32_t prio = task->priority;

    /* 从链表中移除 */
    dm_list_remove(&task->node);

    /* 如果该优先级链表为空, 清除位图 */
    if (dm_list_is_empty(&dm_ready_queue[prio])) {
        dm_priority_group &= ~task->priority_mask;
    }
}

/*===========================================================================
 * 获取最高优先级就绪任务
 *===========================================================================*/

static dm_task_t *dm_sched_get_highest(dm_uint8_t *prio_out)
{
    dm_uint32_t highest_prio;
    dm_task_t  *task;

    if (dm_priority_group == 0) {
        *prio_out = DM_PRIORITY_MAX;
        return DM_NULL;
    }

    highest_prio = dm_find_first_bit(dm_priority_group);
    task = dm_container_of(dm_ready_queue[highest_prio].next,
                           dm_task_t, node);

    *prio_out = (dm_uint8_t)highest_prio;
    return task;
}

/*===========================================================================
 * 执行调度
 *===========================================================================*/

void dm_schedule(void)
{
    dm_base_t level;
    dm_task_t *to_task;
    dm_uint8_t highest_prio;

    /* 关中断 */
    level = dm_hw_interrupt_disable();

    /* 调度器锁定中, 不切换 */
    if (dm_sched_lock_nest > 0) {
        dm_hw_interrupt_enable(level);
        return;
    }

    /* 没有就绪任务 */
    if (dm_priority_group == 0) {
        dm_hw_interrupt_enable(level);
        return;
    }

    /* 获取最高优先级 */
    to_task = dm_sched_get_highest(&highest_prio);

    /* 如果当前任务优先级更高或相同(未让出), 保持运行 */
    if (dm_current_task != DM_NULL &&
        dm_current_task->state == DM_TASK_RUNNING) {

        if (dm_current_task->priority < highest_prio) {
            dm_hw_interrupt_enable(level);
            return;
        }

#if DM_USING_TIME_SLICE
        /* 同优先级且有剩余时间片, 不切换 */
        if (dm_current_task->priority == highest_prio &&
            dm_current_task->remaining_tick > 0) {
            dm_hw_interrupt_enable(level);
            return;
        }
#endif
    }

    if (to_task != dm_current_task) {
        dm_task_t *from_task = dm_current_task;

        /* 更新状态 */
        dm_current_priority = highest_prio;

        /* 从就绪队列移除目标任务 */
        dm_sched_remove(to_task);
        to_task->state = DM_TASK_RUNNING;

        /* 将当前任务放回就绪队列 (如果仍在运行状态) */
        if (from_task != DM_NULL &&
            from_task->state == DM_TASK_RUNNING) {
            dm_sched_insert(from_task);
        }

        /* 更新当前任务 */
        dm_current_task = to_task;

        /* 上下文切换 */
        if (dm_hw_is_in_isr() == DM_TRUE) {
            /* 在中断中: 标记, 退出 ISR 后由 PendSV 切换 */
            dm_hw_trigger_pendsv();
        } else {
            /* 在线程中: 直接触发 PendSV */
            dm_hw_trigger_pendsv();
        }
    }

    dm_hw_interrupt_enable(level);
}

/*===========================================================================
 * PendSV C 处理 (在 PendSV_Handler 汇编中调用)
 *===========================================================================*/

void dm_pendsv_handler_c(void)
{
    dm_task_t *to_task;
    dm_uint8_t highest_prio;

    if (dm_priority_group == 0) {
        return;
    }

    to_task = dm_sched_get_highest(&highest_prio);

    if (to_task != dm_current_task) {
        dm_task_t *from_task = dm_current_task;

        if (to_task != DM_NULL) {
            dm_sched_remove(to_task);
            to_task->state = DM_TASK_RUNNING;
        }

        if (from_task != DM_NULL &&
            from_task->state == DM_TASK_RUNNING) {
            dm_sched_insert(from_task);
        }

        dm_current_priority = highest_prio;
        dm_current_task = to_task;
    }
}

/*===========================================================================
 * 启动调度器
 *===========================================================================*/

void dm_scheduler_start(void)
{
    dm_task_t *to_task;
    dm_uint8_t highest_prio;

    /* 获取最高优先级就绪任务 */
    to_task = dm_sched_get_highest(&highest_prio);

    DM_ASSERT(to_task != DM_NULL);

    /* 设置为当前任务 */
    dm_current_task     = to_task;
    dm_current_priority = highest_prio;

    /* 从就绪队列移除 */
    dm_sched_remove(to_task);
    to_task->state = DM_TASK_RUNNING;

#if DM_USING_SOFT_TIMER
    dm_timer_schedule_start();
#endif

    /* 跳转到第一个任务 (永不返回) */
    dm_hw_start_first_task(to_task->sp);
}

/*===========================================================================
 * Tick 处理 (在 SysTick ISR 中调用)
 *===========================================================================*/

void dm_tick_increase(void)
{
    dm_sys_tick++;

    /* 时间片递减 */
#if DM_USING_TIME_SLICE
    if (dm_current_task != DM_NULL) {
        if (dm_current_task->remaining_tick > 0) {
            dm_current_task->remaining_tick--;
        }
    }
#endif

    /* 处理延时任务 */
    dm_delay_check();

    /* 处理软件定时器 */
#if DM_USING_SOFT_TIMER
    dm_timer_check();
#endif

    /* 触发调度 */
#if DM_USING_PREEMPTION
    dm_hw_trigger_pendsv();
#endif
}

/*===========================================================================
 * 延时链表检查
 *===========================================================================*/

void dm_delay_check(void)
{
    dm_tick_t current_tick = DamoKernelTick();

    while (!dm_list_is_empty(&dm_delay_list)) {
        dm_task_t *task = dm_container_of(dm_delay_list.next,
                                          dm_task_t, delay_node);

        /* 延时链表按时间排序, 如果还没到时间就退出 */
        if ((dm_tick_t)(current_tick - task->wakeup_tick) >= (dm_tick_t)0x80000000UL) {
            break;  /* 还没到唤醒时间 */
        }

        /* 从延时链表移除 */
        dm_list_remove(&task->delay_node);
        task->wakeup_tick = 0;

        /* 恢复任务 (插入就绪队列) */
        dm_sched_insert(task);
    }
}

/*===========================================================================
 * 获取系统 Tick
 *===========================================================================*/

dm_tick_t DamoKernelTick(void)
{
    return dm_sys_tick;
}

/*===========================================================================
 * 临界区
 *===========================================================================*/

void dm_enter_critical(void)
{
    dm_base_t level;

    level = dm_hw_interrupt_disable();

    if (dm_sched_lock_nest < DM_SCHED_LOCK_MAX_NEST) {
        dm_sched_lock_nest++;
    }

    dm_hw_interrupt_enable(level);
}

void dm_exit_critical(void)
{
    dm_base_t level;

    level = dm_hw_interrupt_disable();

    if (dm_sched_lock_nest > 0) {
        dm_sched_lock_nest--;
    }

    if (dm_sched_lock_nest == 0) {
        dm_hw_interrupt_enable(level);

        /* 如果有更高优先级任务就绪, 调度 */
        if (dm_priority_group != 0) {
            dm_uint8_t highest_prio;
            highest_prio = (dm_uint8_t)dm_find_first_bit(dm_priority_group);
            if (dm_current_task != DM_NULL &&
                highest_prio < dm_current_task->priority) {
                dm_schedule();
            }
        }
    } else {
        dm_hw_interrupt_enable(level);
    }
}

dm_int16_t dm_sched_lock_level(void)
{
    return dm_sched_lock_nest;
}
