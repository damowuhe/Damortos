/**
 * @file    dm_task.c
 * @brief   DamoOS 任务管理实现
 * @author  Damo
 * @note    参考 FreeRTOS tasks.c 和 RT-Thread thread.c
 */

#include "dm_kernel.h"
#include "dm_port.h"

/*===========================================================================
 * 空闲任务栈
 *===========================================================================*/

static dm_stack_t dm_idle_stack[DM_IDLE_STACK_SIZE];
static dm_task_t  dm_idle_task;

/*===========================================================================
 * 空闲任务入口
 *===========================================================================*/

static void dm_idle_entry(void *parameter)
{
    (void)parameter;

    while (1) {
        /* 空闲钩子 */
#if DM_USING_IDLE_HOOK
        extern void DamoIdleHook(void);
        DamoIdleHook();
#endif

#if DM_USING_HEAP
        /* 回收已关闭任务的内存 (如果使用了动态分配) */
        /* TODO: 在此处理动态分配任务的回收 */
#endif

        /* 让出 CPU (如果有其他任务就绪) */
        dm_schedule();
    }
}

/*===========================================================================
 * 当前任务
 *===========================================================================*/

dm_task_t *DamoTaskSelf(void)
{
    return dm_current_task;
}

/*===========================================================================
 * 获取任务名
 *===========================================================================*/

const char *DamoTaskGetName(dm_task_t *task)
{
#if DM_NAME_MAX > 0
    return task->name;
#else
    (void)task;
    return "";
#endif
}

/*===========================================================================
 * 任务退出处理
 *===========================================================================*/

static void dm_task_exit(void)
{
    dm_task_t *task = dm_current_task;

    /* 进入临界区 */
    dm_enter_critical();

    /* 从就绪队列移除 */
    dm_sched_remove(task);

    /* 标记为关闭状态 */
    task->state = DM_TASK_CLOSE;

    /* 调用清理回调 */
    if (task->cleanup) {
        task->cleanup(task);
    }

    /* 退出临界区并调度 */
    dm_exit_critical();

    /* 永远不会到达这里 */
    while (1) {
        /* 如果调度器没有切换走, 死循环 */
    }
}

/*===========================================================================
 * 任务初始化
 *===========================================================================*/

dm_err_t DamoTaskInit(dm_task_t        *task,
                      const char       *name,
                      DamoTaskFunction_t entry,
                      void             *parameter,
                      dm_stack_t       *stack_start,
                      dm_uint32_t       stack_size,
                      dm_uint8_t        priority)
{
    dm_base_t level;

    if (task == DM_NULL || entry == DM_NULL || stack_start == DM_NULL) {
        return DM_EINVAL;
    }

    if (stack_size < DM_MIN_STACK_SIZE) {
        return DM_EINVAL;
    }

    if (priority >= DM_PRIORITY_MAX) {
        return DM_EINVAL;
    }

    /* 关中断 */
    level = dm_hw_interrupt_disable();

    /* 清零 TCB */
    {
        dm_uint8_t *p = (dm_uint8_t *)task;
        dm_uint32_t i;
        for (i = 0; i < sizeof(dm_task_t); i++) {
            p[i] = 0;
        }
    }

    /* 设置基本属性 */
#if DM_NAME_MAX > 0
    if (name != DM_NULL) {
        dm_uint32_t i;
        for (i = 0; i < DM_NAME_MAX - 1 && name[i] != '\0'; i++) {
            task->name[i] = name[i];
        }
        task->name[i] = '\0';
    } else {
        task->name[0] = '\0';
    }
#endif

    task->type          = DM_Object_Class_Task;
    task->state         = DM_TASK_INIT;
    task->priority      = priority;
    task->base_priority = priority;
    task->entry         = (void *)entry;
    task->parameter     = parameter;
    task->stack_start   = stack_start;
    task->stack_size    = stack_size;
    task->init_tick     = DM_TIME_SLICE_TICKS;
    task->remaining_tick= DM_TIME_SLICE_TICKS;
    task->error         = DM_EOK;

    /* 计算优先级位图掩码 */
    task->priority_mask = 1UL << priority;

    /* 初始化链表节点 */
    dm_list_init(&task->node);
    dm_list_init(&task->delay_node);
    task->wakeup_tick = 0;

    /* 初始化栈 (栈向下增长, stack_start + stack_size 是栈顶) */
    {
        dm_stack_t *stack_top = stack_start + stack_size;
        task->sp = (dm_stack_t *)dm_hw_stack_init(
            (void *)entry,
            parameter,
            (void *)stack_top,
            (void *)dm_task_exit
        );
    }

#if DM_USING_TASK_NOTIFY
    task->notify_value = 0;
    task->notify_state = 0;
#endif

    /* 恢复中断 */
    dm_hw_interrupt_enable(level);

    return DM_EOK;
}

/*===========================================================================
 * 启动任务 (使其就绪)
 *===========================================================================*/

dm_err_t DamoTaskStartup(dm_task_t *task)
{
    dm_base_t level;

    if (task == DM_NULL) {
        return DM_EINVAL;
    }

    level = dm_hw_interrupt_disable();

    if (task->state == DM_TASK_INIT) {
        /* 放入就绪队列 */
        task->state = DM_TASK_SUSPEND;  /* 先挂起, resume 会放入就绪 */
        dm_hw_interrupt_enable(level);

        /* 恢复任务 (放入就绪队列) */
        DamoTaskResume(task);
    } else {
        dm_hw_interrupt_enable(level);
        return DM_EBUSY;
    }

    return DM_EOK;
}

/*===========================================================================
 * 挂起任务
 *===========================================================================*/

dm_err_t DamoTaskSuspend(dm_task_t *task)
{
    dm_base_t level;

    if (task == DM_NULL) {
        return DM_EINVAL;
    }

    /* 只能挂起自己 */
    if (task != dm_current_task) {
        return DM_EINVAL;
    }

    level = dm_hw_interrupt_disable();

    if (task->state == DM_TASK_READY || task->state == DM_TASK_RUNNING) {
        /* 从就绪队列移除 */
        dm_sched_remove(task);
        task->state = DM_TASK_SUSPEND;
        task->error = DM_EOK;

        /* 调度到其他任务 */
        dm_hw_interrupt_enable(level);
        dm_schedule();
    } else {
        dm_hw_interrupt_enable(level);
    }

    return DM_EOK;
}

/*===========================================================================
 * 恢复任务
 *===========================================================================*/

dm_err_t DamoTaskResume(dm_task_t *task)
{
    dm_base_t level;

    if (task == DM_NULL) {
        return DM_EINVAL;
    }

    level = dm_hw_interrupt_disable();

    if (task->state == DM_TASK_SUSPEND) {
        /* 检查任务是否在延时等待中 */
        if (task->wakeup_tick != 0) {
            /* 取消延时等待 */
            dm_list_remove(&task->delay_node);
            task->wakeup_tick = 0;
        }

        /* 插入就绪队列 */
        dm_sched_insert(task);

        dm_hw_interrupt_enable(level);

        /* 如果恢复的任务优先级更高, 触发调度 */
        if (task->priority < dm_current_priority) {
            dm_schedule();
        }
    } else {
        dm_hw_interrupt_enable(level);
    }

    return DM_EOK;
}

/*===========================================================================
 * 延时
 *===========================================================================*/

dm_err_t DamoTaskDelay(dm_tick_t ticks)
{
    dm_base_t level;

    if (ticks == 0) {
        /* 只让出 CPU */
        DamoTaskYield();
        return DM_EOK;
    }

    level = dm_hw_interrupt_disable();

    /* 从就绪队列移除当前任务 */
    dm_sched_remove(dm_current_task);

    /* 设置唤醒时间 (由 dm_delay_check 在 SysTick 中处理) */
    dm_current_task->wakeup_tick = DamoKernelTick() + ticks;
    dm_current_task->state = DM_TASK_SUSPEND;

    /* 将任务加入延时链表 (按唤醒时间排序) */
    {
        dm_list_t *pos;
        dm_task_t *t;

        /* 找到合适的插入位置 (延时链表按 wakeup_tick 升序) */
        dm_list_for_each(pos, &dm_delay_list) {
            t = dm_container_of(pos, dm_task_t, delay_node);
            if (dm_current_task->wakeup_tick < t->wakeup_tick) {
                break;
            }
        }
        dm_list_insert_before(pos, &dm_current_task->delay_node);
    }

    dm_hw_interrupt_enable(level);

    /* 调度到其他任务 */
    dm_schedule();

    /* 恢复执行后清除错误码 */
    dm_current_task->error = DM_EOK;

    return DM_EOK;
}

/*===========================================================================
 * 毫秒延时
 *===========================================================================*/

dm_err_t DamoTaskDelayMs(dm_uint32_t ms)
{
    dm_tick_t ticks = (ms * DM_TICK_PER_SECOND) / 1000;
    if (ticks == 0) {
        ticks = 1;
    }
    return DamoTaskDelay(ticks);
}

/*===========================================================================
 * 让出 CPU
 *===========================================================================*/

dm_err_t DamoTaskYield(void)
{
    dm_base_t level;

    level = dm_hw_interrupt_disable();

    /* 检查同优先级是否有其他就绪任务 */
    if (!dm_list_is_empty(&dm_ready_queue[dm_current_task->priority])) {
        /* 将当前任务重新放入就绪队列 (放到队尾) */
        dm_sched_remove(dm_current_task);
        dm_sched_insert(dm_current_task);

        dm_hw_interrupt_enable(level);
        dm_schedule();
    } else {
        dm_hw_interrupt_enable(level);
    }

    return DM_EOK;
}

/*===========================================================================
 * 删除任务
 *===========================================================================*/

dm_err_t DamoTaskDelete(dm_task_t *task)
{
    if (task == DM_NULL || task != dm_current_task) {
        return DM_EINVAL;
    }

    /* 调用退出处理 */
    dm_task_exit();

    /* 不会执行到这里 */
    return DM_EOK;
}

/*===========================================================================
 * 设置/获取优先级
 *===========================================================================*/

dm_err_t DamoTaskPrioritySet(dm_task_t *task, dm_uint8_t priority)
{
    dm_base_t level;

    if (task == DM_NULL || priority >= DM_PRIORITY_MAX) {
        return DM_EINVAL;
    }

    level = dm_hw_interrupt_disable();

    task->priority      = priority;
    task->base_priority = priority;
    task->priority_mask = 1UL << priority;

    /* 检查是否需要重新调度 */
    dm_hw_interrupt_enable(level);

    if (priority < dm_current_priority) {
        dm_schedule();
    }

    return DM_EOK;
}

dm_uint8_t DamoTaskPriorityGet(dm_task_t *task)
{
    if (task == DM_NULL) {
        return 0;
    }
    return task->priority;
}

/*===========================================================================
 * 内核初始化
 *===========================================================================*/

void dm_init(void)
{
    /* 初始化调度器 */
    dm_scheduler_init();

    /* 初始化空闲任务 */
    DamoTaskInit(&dm_idle_task,
                 "idle",
                 dm_idle_entry,
                 DM_NULL,
                 dm_idle_stack,
                 DM_IDLE_STACK_SIZE,
                 0);  /* 最低优先级 */

    /* 立即启动空闲任务 */
    DamoTaskStartup(&dm_idle_task);

#if DM_USING_SOFT_TIMER
    /* 初始化软件定时器 */
    dm_timer_init();
#endif
}
