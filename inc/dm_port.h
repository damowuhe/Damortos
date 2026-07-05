/**
 * @file    dm_port.h
 * @brief   DamoOS 移植层接口声明
 * @author  Damo
 * @note    移植到新架构时, 只需实现本文件中声明的函数
 */

#ifndef __DM_PORT_H__
#define __DM_PORT_H__

#include "dm_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * 移植层需要实现的函数
 *===========================================================================*/

/**
 * @brief 初始化任务栈帧
 *
 * @param entry      任务入口函数
 * @param parameter  传递给任务的参数
 * @param stack_end  栈底地址 (高地址端, 因为 Cortex-M 栈向下增长)
 * @param exit_func  任务退出时的回调函数
 *
 * @return 初始化的栈指针值 (指向栈帧顶部)
 *
 * @note 本函数需要根据架构伪造一个"异常返回栈帧", 使得调度器
 *       第一次切换到该任务时, 硬件能自动恢复上下文并开始执行
 */
void *dm_hw_stack_init(void  *entry,
                       void  *parameter,
                       void  *stack_end,
                       void  *exit_func);

/**
 * @brief 关闭全局中断
 * @return 关闭前的状态值 (用于恢复)
 */
dm_base_t dm_hw_interrupt_disable(void);

/**
 * @brief 恢复中断状态
 * @param level dm_hw_interrupt_disable() 的返回值
 */
void dm_hw_interrupt_enable(dm_base_t level);

/**
 * @brief 初始化系统节拍定时器 (SysTick)
 * @note 需配置为 DM_TICK_PER_SECOND 频率
 */
void dm_hw_tick_init(void);

/**
 * @brief 触发 PendSV 异常 (发起上下文切换)
 */
void dm_hw_trigger_pendsv(void);

/**
 * @brief 启动第一个任务
 * @param sp 第一个任务的栈指针
 * @note 本函数不会返回, 直接跳转到第一个任务执行
 */
void dm_hw_start_first_task(void *sp);

/**
 * @brief 断言处理函数 (当 DM_DEBUG 使能时)
 * @param file 文件名
 * @param line 行号
 */
void dm_assert_handler(const char *file, int line);

/**
 * @brief 获取当前是否在中断上下文中
 * @return DM_TRUE=在中断中, DM_FALSE=在线程中
 */
dm_bool_t dm_hw_is_in_isr(void);

/*===========================================================================
 * 内核内部使用的全局变量 (在 port 层定义)
 *===========================================================================*/

/* PendSV 上下文切换使用的中转变量 */
extern dm_uint32_t dm_interrupt_from_task;
extern dm_uint32_t dm_interrupt_to_task;
extern dm_uint32_t dm_switch_flag;

#ifdef __cplusplus
}
#endif

#endif /* __DM_PORT_H__ */
