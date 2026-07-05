/**
 * @file    dm_port.c
 * @brief   DamoOS 移植层: ARM Cortex-M3/M4/M7 (GCC)
 * @author  Damo
 * @note    参考 FreeRTOS portable/GCC/ARM_CM3/port.c
 *          和 RT-Thread libcpu/cortex-m4/cpuport.c
 *
 * 移植关键点:
 *   Cortex-M 异常进入时硬件自动压栈: R0, R1, R2, R3, R12, LR, PC, PSR
 *   软件需手动保存: R4~R11 (由 PendSV_Handler 完成)
 *
 * 栈帧布局 (高地址 → 低地址):
 *   ┌────────────┐ ← stack_end (初始栈顶)
 *   │ R4         │  手动保存区
 *   │ R5         │
 *   │ R6         │
 *   │ R7         │
 *   │ R8         │
 *   │ R9         │
 *   │ R10        │
 *   │ R11        │
 *   ├────────────┤
 *   │ R0         │  硬件自动出栈 (异常返回)
 *   │ R1         │
 *   │ R2         │
 *   │ R3         │
 *   │ R12        │
 *   │ LR         │
 *   │ PC         │
 *   │ PSR        │
 *   └────────────┘ ← sp (实际运行时)
 */

#include "dm_port.h"

/*===========================================================================
 * NVIC 寄存器定义
 *===========================================================================*/

#define NVIC_INT_CTRL       (*(volatile dm_uint32_t *)0xE000ED04)
#define NVIC_PENDSVSET      (1UL << 28)
#define NVIC_SYSTICK_CTRL   (*(volatile dm_uint32_t *)0xE000E010)
#define NVIC_SYSTICK_LOAD   (*(volatile dm_uint32_t *)0xE000E014)
#define NVIC_SYSTICK_VAL    (*(volatile dm_uint32_t *)0xE000E018)
#define NVIC_SYSTICK_CLK    (1UL << 2)
#define NVIC_SYSTICK_INT    (1UL << 1)
#define NVIC_SYSTICK_EN     (1UL << 0)

/* SCB 寄存器 */
#define SCB_ICSR            (*(volatile dm_uint32_t *)0xE000ED04)
#define SCB_SHPR3           (*(volatile dm_uint32_t *)0xE000ED20)
#define SCB_VTOR            (*(volatile dm_uint32_t *)0xE000ED08)

/*===========================================================================
 * 栈帧结构体
 *===========================================================================*/

/**
 * 软件保存的栈帧 (PendSV 中手动压栈)
 */
typedef struct {
    dm_uint32_t r4;
    dm_uint32_t r5;
    dm_uint32_t r6;
    dm_uint32_t r7;
    dm_uint32_t r8;
    dm_uint32_t r9;
    dm_uint32_t r10;
    dm_uint32_t r11;
} dm_sw_frame_t;

/**
 * 硬件自动压栈的栈帧 (异常进入时自动保存)
 */
typedef struct {
    dm_uint32_t r0;
    dm_uint32_t r1;
    dm_uint32_t r2;
    dm_uint32_t r3;
    dm_uint32_t r12;
    dm_uint32_t lr;
    dm_uint32_t pc;
    dm_uint32_t psr;
} dm_hw_frame_t;

/**
 * 完整栈帧 = 手动保存 + 硬件自动保存
 */
typedef struct {
    dm_sw_frame_t sw;
    dm_hw_frame_t hw;
} dm_stack_frame_t;

/*===========================================================================
 * 全局变量
 *===========================================================================*/

dm_uint32_t dm_interrupt_from_task = 0;
dm_uint32_t dm_interrupt_to_task   = 0;
dm_uint32_t dm_switch_flag         = 0;

/* 临界区嵌套计数 */
static dm_uint32_t dm_critical_nesting = 0;

/*===========================================================================
 * 栈初始化
 *===========================================================================*/

void *dm_hw_stack_init(void  *entry,
                       void  *parameter,
                       void  *stack_end,
                       void  *exit_func)
{
    dm_stack_frame_t *frame;
    dm_uint32_t *stk;
    dm_uint32_t i;

    /* 栈向下对齐到 8 字节 */
    stk = (dm_uint32_t *)(((dm_uint32_t)stack_end) & ~7UL);

    /* 预留栈帧空间 */
    stk -= sizeof(dm_stack_frame_t) / sizeof(dm_uint32_t);

    frame = (dm_stack_frame_t *)stk;

    /* 用已知值填充 (调试时方便识别未初始化的栈) */
    for (i = 0; i < sizeof(dm_stack_frame_t) / sizeof(dm_uint32_t); i++) {
        stk[i] = 0xDEADBEEF;
    }

    /* 硬件自动出栈寄存器 */
    frame->hw.r0  = (dm_uint32_t)parameter;
    frame->hw.r1  = 0;
    frame->hw.r2  = 0;
    frame->hw.r3  = 0;
    frame->hw.r12 = 0;
    frame->hw.lr  = (dm_uint32_t)exit_func;     /* 任务返回时执行的函数 */
    frame->hw.pc  = (dm_uint32_t)entry;          /* 任务入口 */
    frame->hw.psr = 0x01000000UL;                /* Thumb 模式 */

    return (void *)stk;
}

/*===========================================================================
 * 中断控制
 *===========================================================================*/

/**
 * 关闭全局中断 (PRIMASK 方式)
 */
dm_base_t dm_hw_interrupt_disable(void)
{
    dm_uint32_t primask;

    __asm volatile (
        "MRS %0, PRIMASK    \n"
        "CPSID I            \n"
        : "=r" (primask)
        :
        : "memory"
    );

    return (dm_base_t)(primask & 1);
}

/**
 * 恢复中断状态
 */
void dm_hw_interrupt_enable(dm_base_t level)
{
    if (level == 0) {
        __asm volatile (
            "CPSIE I        \n"
            :
            :
            : "memory"
        );
    }
}

/*===========================================================================
 * 触发 PendSV
 *===========================================================================*/

void dm_hw_trigger_pendsv(void)
{
    NVIC_INT_CTRL = NVIC_PENDSVSET;
    __asm volatile ("DSB" ::: "memory");
    __asm volatile ("ISB" ::: "memory");
}

/*===========================================================================
 * 判断是否在中断中
 *===========================================================================*/

dm_bool_t dm_hw_is_in_isr(void)
{
    dm_uint32_t ipsr;
    __asm volatile ("MRS %0, IPSR" : "=r" (ipsr));
    return (ipsr != 0) ? DM_TRUE : DM_FALSE;
}

/*===========================================================================
 * SysTick 初始化
 *===========================================================================*/

void dm_hw_tick_init(void)
{
    /* 根据 DM_TICK_PER_SECOND 计算重装值 */
    extern dm_uint32_t SystemCoreClock;

    dm_uint32_t reload = SystemCoreClock / DM_TICK_PER_SECOND;

    /* 设置重装值 */
    NVIC_SYSTICK_LOAD = reload - 1;
    NVIC_SYSTICK_VAL  = 0;

    /* 使能 SysTick: 使用内核时钟, 使能中断, 使能计数器 */
    NVIC_SYSTICK_CTRL = NVIC_SYSTICK_CLK | NVIC_SYSTICK_INT | NVIC_SYSTICK_EN;
}

/*===========================================================================
 * 断言处理
 *===========================================================================*/

DM_WEAK void dm_assert_handler(const char *file, int line)
{
    (void)file;
    (void)line;

    /* 关闭中断 */
    __asm volatile ("CPSID I" ::: "memory");

    /* 死循环 - 用户可以在这里设置断点 */
    while (1) {
        __asm volatile ("NOP");
    }
}

/*===========================================================================
 * PendSV 上下文切换 (汇编实现)
 *
 * PendSV 是优先级最低的异常, 当所有 ISR 执行完毕后才会响应
 * 这保证了上下文切换不会打断 ISR 的执行
 *===========================================================================*/

__attribute__((naked)) void PendSV_Handler(void)
{
    __asm volatile (
        /* 检查是否在中断嵌套中, 如果是则不切换上下文 */
        "MRS    R0, IPSR               \n"  /* 读当前异常号 */
        "CMP    R0, #0                 \n"  /* 检查是否在线程模式 */
        "BNE    PendSV_Exit            \n"  /* 在 ISR 中, 直接退出 */

        /* 保存 R4-R11 到当前任务栈 */
        "MRS    R0, PSP                \n"  /* 获取线程栈指针 */

#if (DM_USING_STACK_CHECK == 1)
        /* 栈溢出检查: 如果 sp < 栈底, 说明栈溢出 */
        "LDR    R2, =dm_current_task   \n"
        "LDR    R1, [R2]               \n"  /* R1 = dm_current_task */
        "LDR    R2, [R1, #0]           \n"  /* R2 = dm_current_task->sp (第一个成员) */
        /* ... 简单检查省略, 完整版在 dm_task.c 中 */
#endif

        "STMDB  R0!, {R4-R11}          \n"  /* 压栈 R4-R11 */

        /* 保存当前任务栈指针到 dm_current_task->sp */
        "LDR    R2, =dm_current_task   \n"
        "LDR    R1, [R2]               \n"  /* R1 = dm_current_task */
        "STR    R0, [R1]               \n"  /* 写入 sp (TCB 第一个字段) */

        /* 调用 dm_pendsv_handler_c() 选择下一个任务 */
        "PUSH   {R14}                  \n"
        "BL     dm_pendsv_handler_c    \n"
        "POP    {R14}                  \n"

        /* 从新任务恢复 R4-R11 */
        "LDR    R2, =dm_current_task   \n"
        "LDR    R1, [R2]               \n"  /* R1 = dm_current_task */
        "LDR    R0, [R1]               \n"  /* R0 = dm_current_task->sp */

        "LDMIA  R0!, {R4-R11}          \n"  /* 出栈 R4-R11 */
        "MSR    PSP, R0                \n"  /* 更新 PSP */

        /* 异常返回 (硬件自动出栈 R0-R3,R12,LR,PC,PSR) */
        "PendSV_Exit:                  \n"
        "MOV    LR, #0xFFFFFFFD        \n"  /* EXC_RETURN: 返回线程模式, 使用 PSP */
        "BX     LR                     \n"
    );
}

/*===========================================================================
 * SVC 启动第一个任务
 *
 * SVC 异常在调用 dm_hw_start_first_task 时通过 SVC 指令触发
 *===========================================================================*/

__attribute__((naked)) void SVC_Handler(void)
{
    __asm volatile (
        "LDR    R2, =dm_current_task   \n"
        "LDR    R1, [R2]               \n"  /* R1 = dm_current_task */
        "LDR    R0, [R1]               \n"  /* R0 = dm_current_task->sp */

        "LDMIA  R0!, {R4-R11}          \n"  /* 恢复 R4-R11 */
        "MSR    PSP, R0                \n"  /* 设置 PSP */

        "MOV    LR, #0xFFFFFFFD        \n"  /* EXC_RETURN: 线程模式 + PSP */

        /* 设置 CONTROL 寄存器, 使用 PSP */
        "MOV    R0, #2                 \n"
        "MSR    CONTROL, R0            \n"
        "ISB                           \n"

        "BX     LR                     \n"  /* 跳转到第一个任务 */
    );
}

/*===========================================================================
 * 启动第一个任务
 *===========================================================================*/

void dm_hw_start_first_task(void *sp)
{
    (void)sp;  /* sp 已经通过 dm_current_task->sp 传递 */

    /* 将 PendSV 设置为最低优先级 */
    SCB_SHPR3 |= (0xFFUL << 16);

    /* 通过 SVC 异常启动第一个任务 */
    __asm volatile (
        "SVC #0            \n"
        :
        :
        : "memory"
    );
}

/*===========================================================================
 * SysTick 中断处理
 *===========================================================================*/

extern void dm_tick_increase(void);

void SysTick_Handler(void)
{
    /* 进入中断 */
    dm_tick_increase();

    /* 触发上下文切换 (如果有更高优先级任务就绪) */
    /* dm_hw_trigger_pendsv() */
}
