/**
 * @file    dm_ipc.c
 * @brief   DamoOS IPC 实现 (信号量 / 互斥量 / 任务通知)
 * @author  Damo
 * @note    参考 FreeRTOS queue.c 和 RT-Thread ipc.c
 */

#include "dm_kernel.h"
#include "dm_port.h"

/*===========================================================================
 * 内部辅助函数
 *===========================================================================*/

/**
 * @brief 将当前任务挂起到 IPC 对象的等待链表上, 并开始超时计时
 *
 * @param suspend_list IPC 对象的等待链表
 * @param timeout      超时值
 * @param flag         等待方式 (FIFO/PRIO)
 *
 * @return DM_EOK=成功获得资源, DM_ETIMEOUT=超时
 */
static dm_err_t dm_ipc_suspend(dm_list_t  *suspend_list,
                                dm_tick_t   timeout,
                                dm_uint8_t  flag)
{
    dm_base_t level;

    level = dm_hw_interrupt_disable();

    /* 从就绪队列移除当前任务 */
    dm_sched_remove(dm_current_task);
    dm_current_task->state = DM_TASK_SUSPEND;

    /* 插入到 IPC 等待链表 */
    if (flag == DM_IPC_FLAG_PRIO) {
        /* 按优先级插入 (高优先级在前) */
        dm_list_t *pos;
        dm_task_t *t;
        dm_list_for_each(pos, suspend_list) {
            t = dm_container_of(pos, dm_task_t, node);
            if (dm_current_task->priority < t->priority) {
                break;  /* 当前任务优先级更高, 插在前面 */
            }
        }
        dm_list_insert_before(pos, &dm_current_task->node);
    } else {
        /* FIFO: 插入队尾 */
        dm_list_insert_tail(suspend_list, &dm_current_task->node);
    }

    /* 如果设置了超时, 加入延时链表 */
    if (timeout != DM_WAIT_FOREVER && timeout > 0) {
        dm_tick_t current_tick = DamoKernelTick();
        dm_list_t *pos;
        dm_task_t *t;

        dm_current_task->wakeup_tick = current_tick + timeout;
        dm_current_task->error = DM_ETIMEOUT;  /* 预设超时 */

        /* 按唤醒时间插入延时链表 */
        dm_list_for_each(pos, &dm_delay_list) {
            t = dm_container_of(pos, dm_task_t, delay_node);
            if (dm_current_task->wakeup_tick < t->wakeup_tick) {
                break;
            }
        }
        dm_list_insert_before(pos, &dm_current_task->delay_node);
    } else {
        dm_current_task->error = DM_EOK;
    }

    dm_hw_interrupt_enable(level);

    /* 调度到其他任务 */
    dm_schedule();

    /* 恢复后返回错误码 */
    return dm_current_task->error;
}

/**
 * @brief 从 IPC 等待队列唤醒一个任务
 *
 * @param suspend_list IPC 等待链表
 * @param error        返回给任务的错误码
 */
static void dm_ipc_resume_one(dm_list_t *suspend_list, dm_err_t error)
{
    dm_task_t *task;

    if (dm_list_is_empty(suspend_list)) {
        return;
    }

    /* 取链表第一个 */
    task = dm_container_of(suspend_list->next, dm_task_t, node);

    /* 从 IPC 等待链表移除 */
    dm_list_remove(&task->node);

    /* 从延时链表移除 (如果有超时) */
    if (task->wakeup_tick != 0) {
        dm_list_remove(&task->delay_node);
        task->wakeup_tick = 0;
    }

    /* 设置错误码 (DM_EOK 表示成功获取资源) */
    task->error = error;

    /* 插入就绪队列 */
    dm_sched_insert(task);
}

/*===========================================================================
 * 信号量实现
 *===========================================================================*/

#if DM_USING_SEMAPHORE

dm_err_t DamoSemInit(dm_sem_t    *sem,
                     const char  *name,
                     dm_uint16_t  value,
                     dm_uint16_t  max_value,
                     dm_uint8_t   flag)
{
    if (sem == DM_NULL) return DM_EINVAL;
    (void)name;

    sem->type  = DM_Object_Class_Semaphore;
    sem->flag  = flag;
    sem->value = value;
    sem->max_value = (max_value > 0) ? max_value : 0xFFFF;
    dm_list_init(&sem->suspend_list);

    return DM_EOK;
}

dm_err_t DamoSemTake(dm_sem_t *sem, dm_tick_t timeout)
{
    dm_base_t level;
    dm_err_t ret;

    if (sem == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 信号量可用 */
    if (sem->value > 0) {
        sem->value--;
        dm_hw_interrupt_enable(level);
        return DM_EOK;
    }

    /* 非阻塞模式, 不可用直接返回 */
    if (timeout == DM_NO_WAIT) {
        dm_hw_interrupt_enable(level);
        return DM_EEMPTY;
    }

    dm_hw_interrupt_enable(level);

    /* 阻塞等待 */
    ret = dm_ipc_suspend(&sem->suspend_list, timeout, sem->flag);

    /* 如果没有超时, 再尝试获取信号量 */
    if (ret == DM_EOK) {
        level = dm_hw_interrupt_disable();
        if (sem->value > 0) {
            sem->value--;
            dm_hw_interrupt_enable(level);
            return DM_EOK;
        }
        dm_hw_interrupt_enable(level);
        return DM_ERROR;
    }

    return ret;
}

dm_err_t DamoSemGive(dm_sem_t *sem)
{
    dm_base_t level;

    if (sem == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 有任务在等待, 直接唤醒 */
    if (!dm_list_is_empty(&sem->suspend_list)) {
        dm_ipc_resume_one(&sem->suspend_list, DM_EOK);
        dm_hw_interrupt_enable(level);

        /* 如果有更高优先级任务被唤醒, 触发调度 */
        dm_schedule();
        return DM_EOK;
    }

    /* 没有等待者, 增加计数 */
    if (sem->value < sem->max_value) {
        sem->value++;
        dm_hw_interrupt_enable(level);
        return DM_EOK;
    }

    dm_hw_interrupt_enable(level);
    return DM_EFULL;
}

dm_err_t DamoSemGiveFromISR(dm_sem_t *sem)
{
    if (sem == DM_NULL) return DM_EINVAL;

    /* 有任务在等待, 直接唤醒 */
    if (!dm_list_is_empty(&sem->suspend_list)) {
        dm_ipc_resume_one(&sem->suspend_list, DM_EOK);
        dm_hw_trigger_pendsv();
        return DM_EOK;
    }

    /* 增加计数 */
    if (sem->value < sem->max_value) {
        sem->value++;
        return DM_EOK;
    }

    return DM_EFULL;
}

dm_err_t DamoSemDelete(dm_sem_t *sem)
{
    dm_base_t level;

    if (sem == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 唤醒所有等待者, 返回错误 */
    while (!dm_list_is_empty(&sem->suspend_list)) {
        dm_ipc_resume_one(&sem->suspend_list, DM_ERROR);
    }

    dm_hw_interrupt_enable(level);
    return DM_EOK;
}

dm_uint16_t DamoSemGetValue(dm_sem_t *sem)
{
    if (sem == DM_NULL) return 0;
    return sem->value;
}

#endif /* DM_USING_SEMAPHORE */

/*===========================================================================
 * 互斥量实现 (带优先级继承)
 *===========================================================================*/

#if DM_USING_MUTEX

dm_err_t DamoMutexInit(dm_mutex_t  *mutex,
                       const char  *name,
                       dm_uint8_t   flag)
{
    if (mutex == DM_NULL) return DM_EINVAL;
    (void)name;

    mutex->type  = DM_Object_Class_Mutex;
    mutex->flag  = flag;
    mutex->value = 1;             /* 1 = 可用 */
    mutex->hold  = 0;
    mutex->original_priority = 0;
    mutex->owner = DM_NULL;
    dm_list_init(&mutex->suspend_list);

    return DM_EOK;
}

dm_err_t DamoMutexTake(dm_mutex_t *mutex, dm_tick_t timeout)
{
    dm_base_t level;
    dm_err_t ret;

    if (mutex == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 已经被当前任务持有 (递归锁) */
    if (mutex->owner == dm_current_task) {
        mutex->hold++;
        dm_hw_interrupt_enable(level);
        return DM_EOK;
    }

    /* 互斥量可用 */
    if (mutex->value == 1) {
        mutex->value = 0;
        mutex->hold  = 1;
        mutex->owner = dm_current_task;
        mutex->original_priority = dm_current_task->priority;
        dm_hw_interrupt_enable(level);
        return DM_EOK;
    }

    /* 非阻塞 */
    if (timeout == DM_NO_WAIT) {
        dm_hw_interrupt_enable(level);
        return DM_EBUSY;
    }

    /* 优先级继承: 如果当前任务优先级高于持有者, 提升持有者优先级 */
    if (dm_current_task->priority < mutex->owner->priority) {
        dm_sched_remove(mutex->owner);
        mutex->owner->priority = dm_current_task->priority;
        mutex->owner->priority_mask = 1UL << dm_current_task->priority;
        dm_sched_insert(mutex->owner);
    }

    dm_hw_interrupt_enable(level);

    /* 阻塞等待 */
    ret = dm_ipc_suspend(&mutex->suspend_list, timeout, DM_IPC_FLAG_PRIO);

    if (ret == DM_EOK) {
        /* 被唤醒, 获取互斥量 */
        level = dm_hw_interrupt_disable();
        mutex->value = 0;
        mutex->hold  = 1;
        mutex->owner = dm_current_task;
        mutex->original_priority = dm_current_task->priority;
        dm_hw_interrupt_enable(level);
    }

    return ret;
}

dm_err_t DamoMutexGive(dm_mutex_t *mutex)
{
    dm_base_t level;

    if (mutex == DM_NULL) return DM_EINVAL;

    /* 只有持有者可以释放 */
    if (mutex->owner != dm_current_task) {
        return DM_ERROR;
    }

    level = dm_hw_interrupt_disable();

    /* 递归锁减少持有计数 */
    if (mutex->hold > 1) {
        mutex->hold--;
        dm_hw_interrupt_enable(level);
        return DM_EOK;
    }

    /* 恢复持有者的原始优先级 (优先级继承) */
    if (dm_current_task->priority != mutex->original_priority) {
        dm_sched_remove(dm_current_task);
        dm_current_task->priority = mutex->original_priority;
        dm_current_task->priority_mask = 1UL << mutex->original_priority;
        dm_sched_insert(dm_current_task);
    }

    /* 有等待者, 唤醒一个 */
    if (!dm_list_is_empty(&mutex->suspend_list)) {
        dm_task_t *new_owner;

        new_owner = dm_container_of(mutex->suspend_list.next,
                                    dm_task_t, node);

        dm_ipc_resume_one(&mutex->suspend_list, DM_EOK);

        /* 转移所有权给被唤醒的任务 (设置互斥量状态) */
        mutex->owner = new_owner;
        mutex->hold  = 0;  /* 被唤醒的任务会在 resume 后设置 hold=1 */
        mutex->original_priority = new_owner->priority;

        dm_hw_interrupt_enable(level);
        dm_schedule();
        return DM_EOK;
    }

    /* 无等待者, 释放互斥量 */
    mutex->value = 1;
    mutex->hold  = 0;
    mutex->owner = DM_NULL;
    mutex->original_priority = 0;

    dm_hw_interrupt_enable(level);
    dm_schedule();

    return DM_EOK;
}

dm_err_t DamoMutexDelete(dm_mutex_t *mutex)
{
    dm_base_t level;

    if (mutex == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 如果是当前任务持有, 释放 */
    if (mutex->owner == dm_current_task) {
        mutex->value = 1;
        mutex->hold  = 0;
        mutex->owner = DM_NULL;
    }

    /* 唤醒所有等待者 */
    while (!dm_list_is_empty(&mutex->suspend_list)) {
        dm_ipc_resume_one(&mutex->suspend_list, DM_ERROR);
    }

    dm_hw_interrupt_enable(level);
    dm_schedule();

    return DM_EOK;
}

dm_task_t *DamoMutexGetOwner(dm_mutex_t *mutex)
{
    if (mutex == DM_NULL) return DM_NULL;
    return mutex->owner;
}

#endif /* DM_USING_MUTEX */

/*===========================================================================
 * 任务通知实现 (FreeRTOS 精髓)
 *===========================================================================*/

#if DM_USING_TASK_NOTIFY

dm_err_t DamoTaskNotify(dm_task_t  *task,
                        dm_uint32_t value,
                        dm_uint8_t  action)
{
    dm_base_t level;

    if (task == DM_NULL) {
        task = dm_current_task;
    }

    level = dm_hw_interrupt_disable();

    switch (action) {
    case 0:  /* 仅唤醒, 不改变值 */
        break;
    case 1:  /* 置位 */
        task->notify_value |= value;
        break;
    case 2:  /* 递增 */
        task->notify_value++;
        break;
    case 3:  /* 覆盖 */
    default:
        task->notify_value = value;
        break;
    }

    /* 如果任务正在等待通知, 唤醒它 */
    if (task->notify_state == 1) {
        task->notify_state = 2;  /* 已通知 */

        /* 从延时链表移除 */
        if (task->wakeup_tick != 0) {
            dm_list_remove(&task->delay_node);
            task->wakeup_tick = 0;
        }

        /* 从挂起状态恢复 */
        if (task->state == DM_TASK_SUSPEND) {
            dm_sched_insert(task);
        }
    }

    dm_hw_interrupt_enable(level);

    /* 如果通知了自己以外的更高优先级任务, 调度 */
    if (task != dm_current_task &&
        task->priority < dm_current_task->priority) {
        dm_schedule();
    }

    return DM_EOK;
}

dm_err_t DamoTaskNotifyFromISR(dm_task_t  *task,
                               dm_uint32_t value,
                               dm_uint8_t  action)
{
    /* ISR 中不允许调度, 只做标记 */
    if (task == DM_NULL) {
        task = dm_current_task;
    }

    switch (action) {
    case 0:  task->notify_value = task->notify_value; break;
    case 1:  task->notify_value |= value; break;
    case 2:  task->notify_value++; break;
    case 3:  task->notify_value = value; break;
    default: break;
    }

    if (task->notify_state == 1) {
        task->notify_state = 2;

        if (task->wakeup_tick != 0) {
            dm_list_remove(&task->delay_node);
            task->wakeup_tick = 0;
        }

        if (task->state == DM_TASK_SUSPEND) {
            dm_sched_insert(task);
        }
    }

    dm_hw_trigger_pendsv();
    return DM_EOK;
}

dm_uint32_t DamoTaskNotifyWait(dm_tick_t timeout,
                               dm_bool_t clear_on_exit)
{
    dm_base_t level;
    dm_uint32_t ret_value;

    level = dm_hw_interrupt_disable();

    /* 检查是否已经收到通知 */
    if (dm_current_task->notify_state == 2) {
        ret_value = dm_current_task->notify_value;
        if (clear_on_exit) {
            dm_current_task->notify_value = 0;
        }
        dm_current_task->notify_state = 0;
        dm_hw_interrupt_enable(level);
        return ret_value;
    }

    /* 非阻塞 */
    if (timeout == DM_NO_WAIT) {
        dm_hw_interrupt_enable(level);
        return 0;
    }

    /* 设置等待状态 */
    dm_current_task->notify_state = 1;

    dm_hw_interrupt_enable(level);

    /* 阻塞等待 (利用延时机制) */
    {
        dm_base_t lvl;

        lvl = dm_hw_interrupt_disable();

        dm_sched_remove(dm_current_task);
        dm_current_task->state = DM_TASK_SUSPEND;

        if (timeout != DM_WAIT_FOREVER && timeout > 0) {
            dm_tick_t current_tick = DamoKernelTick();
            dm_list_t *pos;
            dm_task_t *t;

            dm_current_task->wakeup_tick = current_tick + timeout;

            dm_list_for_each(pos, &dm_delay_list) {
                t = dm_container_of(pos, dm_task_t, delay_node);
                if (dm_current_task->wakeup_tick < t->wakeup_tick) {
                    break;
                }
            }
            dm_list_insert_before(pos, &dm_current_task->delay_node);
        }

        dm_hw_interrupt_enable(lvl);
        dm_schedule();
    }

    /* 恢复执行 */
    level = dm_hw_interrupt_disable();
    ret_value = dm_current_task->notify_value;
    if (clear_on_exit) {
        dm_current_task->notify_value = 0;
    }
    dm_current_task->notify_state = 0;
    dm_hw_interrupt_enable(level);

    return ret_value;
}

void DamoTaskNotifyClear(void)
{
    dm_base_t level;

    level = dm_hw_interrupt_disable();
    dm_current_task->notify_value = 0;
    dm_current_task->notify_state = 0;
    dm_hw_interrupt_enable(level);
}

#endif /* DM_USING_TASK_NOTIFY */
