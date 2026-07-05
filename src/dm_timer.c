/**
 * @file    dm_timer.c
 * @brief   DamoOS 软件定时器实现
 * @author  Damo
 * @note    简化版: 有序链表 + SysTick ISR 中回调
 */

#include "dm_kernel.h"
#include "dm_port.h"

#if DM_USING_SOFT_TIMER

/*===========================================================================
 * 定时器链表头 (按超时时间排序)
 *===========================================================================*/

static dm_list_t dm_timer_list;

/*===========================================================================
 * 初始化定时器系统
 *===========================================================================*/

void dm_timer_init(void)
{
    dm_list_init(&dm_timer_list);
}

void dm_timer_schedule_start(void)
{
    /* 定时器系统已在 dm_timer_init 中初始化, 调度器启动时无需额外操作 */
}

/*===========================================================================
 * 初始化定时器
 *===========================================================================*/

dm_err_t DamoTimerInit(dm_timer_t  *timer,
                       const char  *name,
                       void       (*callback)(void *parameter),
                       void        *parameter,
                       dm_tick_t    ticks,
                       dm_uint8_t   flag)
{
    if (timer == DM_NULL || callback == DM_NULL || ticks == 0) {
        return DM_EINVAL;
    }
    (void)name;

    timer->type     = DM_Object_Class_Timer;
    timer->flag     = flag;
    timer->state    = 0;  /* 停止 */
    timer->callback = callback;
    timer->parameter = parameter;
    timer->init_tick = ticks;
    timer->timeout_tick = 0;
    dm_list_init(&timer->node);

    return DM_EOK;
}

/*===========================================================================
 * 启动定时器
 *===========================================================================*/

dm_err_t DamoTimerStart(dm_timer_t *timer)
{
    dm_base_t level;
    dm_list_t *pos;
    dm_timer_t *t;

    if (timer == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    /* 已经在运行, 先移除 */
    if (timer->state == 1) {
        dm_list_remove(&timer->node);
    }

    /* 计算绝对超时时间 */
    timer->timeout_tick = DamoKernelTick() + timer->init_tick;
    timer->state = 1;

    /* 按超时时间插入有序链表 */
    dm_list_for_each(pos, &dm_timer_list) {
        t = dm_container_of(pos, dm_timer_t, node);
        if (timer->timeout_tick < t->timeout_tick) {
            break;
        }
    }
    dm_list_insert_before(pos, &timer->node);

    dm_hw_interrupt_enable(level);
    return DM_EOK;
}

/*===========================================================================
 * 停止定时器
 *===========================================================================*/

dm_err_t DamoTimerStop(dm_timer_t *timer)
{
    dm_base_t level;

    if (timer == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    if (timer->state == 1) {
        dm_list_remove(&timer->node);
        timer->state = 0;
    }

    dm_hw_interrupt_enable(level);
    return DM_EOK;
}

/*===========================================================================
 * 重启定时器
 *===========================================================================*/

dm_err_t DamoTimerReset(dm_timer_t *timer, dm_tick_t ticks)
{
    dm_base_t level;

    if (timer == DM_NULL || ticks == 0) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    if (timer->state == 1) {
        dm_list_remove(&timer->node);
    }

    timer->init_tick = ticks;
    timer->timeout_tick = DamoKernelTick() + ticks;
    timer->state = 1;

    /* 重新插入有序链表 */
    {
        dm_list_t *pos;
        dm_timer_t *t;
        dm_list_for_each(pos, &dm_timer_list) {
            t = dm_container_of(pos, dm_timer_t, node);
            if (timer->timeout_tick < t->timeout_tick) {
                break;
            }
        }
        dm_list_insert_before(pos, &timer->node);
    }

    dm_hw_interrupt_enable(level);
    return DM_EOK;
}

/*===========================================================================
 * 删除定时器
 *===========================================================================*/

dm_err_t DamoTimerDelete(dm_timer_t *timer)
{
    dm_base_t level;

    if (timer == DM_NULL) return DM_EINVAL;

    level = dm_hw_interrupt_disable();

    if (timer->state == 1) {
        dm_list_remove(&timer->node);
        timer->state = 0;
    }

    dm_hw_interrupt_enable(level);
    return DM_EOK;
}

/*===========================================================================
 * 定时器状态查询
 *===========================================================================*/

dm_bool_t DamoTimerIsActive(dm_timer_t *timer)
{
    if (timer == DM_NULL) return DM_FALSE;
    return (timer->state == 1) ? DM_TRUE : DM_FALSE;
}

/*===========================================================================
 * 定时器检查 (在 SysTick ISR 中调用)
 *===========================================================================*/

void dm_timer_check(void)
{
    dm_tick_t current_tick;
    dm_timer_t *timer;
    dm_list_t *pos, *n;

    current_tick = DamoKernelTick();

    /* 遍历定时器链表 (按超时时间排序, 到时间未超时的退出) */
    dm_list_for_each_safe(pos, n, &dm_timer_list) {
        timer = dm_container_of(pos, dm_timer_t, node);

        /* 检查是否超时 */
        if ((dm_tick_t)(current_tick - timer->timeout_tick) < 0x80000000UL) {
            /* tick 已超过 timeout_tick (或未回绕) */

            /* 从链表移除 */
            dm_list_remove(&timer->node);
            timer->state = 0;

            /* 执行回调 */
            if (timer->callback != DM_NULL) {
                timer->callback(timer->parameter);
            }

            /* 周期定时器重新插入 */
            if (timer->flag == DM_TIMER_PERIODIC) {
                timer->timeout_tick = current_tick + timer->init_tick;
                timer->state = 1;

                /* 重新插入排序 */
                {
                    dm_list_t *p;
                    dm_timer_t *t;
                    int inserted = 0;
                    for (p = dm_timer_list.next; p != &dm_timer_list; p = p->next) {
                        t = dm_container_of(p, dm_timer_t, node);
                        if (timer->timeout_tick < t->timeout_tick) {
                            dm_list_insert_before(p, &timer->node);
                            inserted = 1;
                            break;
                        }
                    }
                    if (!inserted) {
                        dm_list_insert_tail(&dm_timer_list, &timer->node);
                    }
                }
            }
        } else {
            /* 后面的都没超时, 退出 */
            break;
        }
    }
}

#endif /* DM_USING_SOFT_TIMER */
