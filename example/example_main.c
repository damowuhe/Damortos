/**
 * @file    main.c
 * @brief   DamoOS 使用示例 (AT32F421 / STM32)
 * @note    演示: 多任务 / 信号量 / 互斥量 / 任务通知 / 定时器 / 堆
 *
 * 编译链接:
 *   1. 将 damo_os/ 目录加入 include path
 *   2. 将 dm_port.c, dm_task.c, dm_sched.c, dm_ipc.c, dm_timer.c, dm_heap.c 加入编译
 *   3. 确保 SystemCoreClock 已定义 (CMSIS 提供)
 *   4. 中断向量表中有 PendSV_Handler, SVC_Handler, SysTick_Handler (dm_port.c 已提供)
 */

#include "dm_kernel.h"

/*===========================================================================
 * 全局变量
 *===========================================================================*/

/* 任务栈 (静态分配) */
static dm_stack_t led_task_stack[128];
static dm_stack_t uart_task_stack[256];
static dm_stack_t sensor_task_stack[128];

/* 任务控制块 */
static dm_task_t led_task;
static dm_task_t uart_task;
static dm_task_t sensor_task;

/* 信号量 (用于 UART 发送完成通知) */
static dm_sem_t uart_tx_sem;

/* 互斥量 (保护共享资源, 如 I2C 总线) */
static dm_mutex_t i2c_mutex;

/* 定时器 (LED 闪烁) */
static dm_timer_t led_blink_timer;

/*===========================================================================
 * 任务入口
 *===========================================================================*/

/**
 * LED 闪烁任务
 */
static void LedTask(void *param)
{
    (void)param;

    while (1) {
        /* 模拟 LED 操作 */
        /* GPIO_Toggle(LED_PIN); */

        /* 延时 500ms */
        DamoTaskDelayMs(500);
    }
}

/**
 * UART 通信任务
 */
static void UartTask(void *param)
{
    (void)param;

    while (1) {
        /* 等待 UART 发送完成信号量 */
        dm_err_t ret = DamoSemTake(&uart_tx_sem, DM_WAIT_FOREVER);

        if (ret == DM_EOK) {
            /* 信号量获取成功, UART 空闲, 可以发送 */
            /* UART_Send("Hello DamoOS\r\n", 13); */
        }
    }
}

/**
 * 传感器采集任务 (使用互斥量保护共享资源)
 */
static void SensorTask(void *param)
{
    (void)param;
    dm_uint32_t data = 0;

    while (1) {
        /* 获取 I2C 互斥量 */
        if (DamoMutexTake(&i2c_mutex, DM_WAIT_FOREVER) == DM_EOK) {
            /* I2C 总线被我独占 */
            /* data = I2C_ReadSensor(); */

            /* 释放互斥量 */
            DamoMutexGive(&i2c_mutex);
        }

        /* 使用任务通知向 UART 任务发送信号 */
        DamoTaskNotify(&uart_task, data, 3);  /* 覆盖写入通知值 */

        DamoTaskDelayMs(1000);
    }
}

/**
 * 定时器回调 (在 SysTick ISR 中执行, 需快速返回!)
 */
static void TimerHandler(void *param)
{
    (void)param;

    /* GPIO_Toggle(LED2); */
    /* 注意: 不要在定时器回调中做耗时操作! */
}

/*===========================================================================
 * 系统启动钩子 (可选)
 *===========================================================================*/

#if DM_USING_IDLE_HOOK
void DamoIdleHook(void)
{
    /* 空闲时执行 (如进入低功耗模式) */
    /* __WFI(); */
}
#endif

/*===========================================================================
 * 主函数
 *===========================================================================*/

int main(void)
{
    /* ---- 1. 硬件初始化 ---- */
    /* SystemClock_Config();   // 初始化时钟 (需自己实现) */
    /* GPIO_Init();            // 初始化 GPIO */
    /* UART_Init();            // 初始化 UART */
    /* I2C_Init();             // 初始化 I2C */

    /* ---- 2. 内核初始化 (创建空闲任务) ---- */
    dm_init();

    /* ---- 3. 创建 IPC 对象 ---- */
    DamoSemInit(&uart_tx_sem, "uart_sem", 1, 1, DM_IPC_FLAG_PRIO);
    DamoMutexInit(&i2c_mutex, "i2c_mtx", DM_IPC_FLAG_PRIO);

    /* ---- 4. 创建任务 ---- */
    DamoTaskInit(&led_task, "led", LedTask, DM_NULL,
                 led_task_stack, 128, 5);     /* 优先级 5 */
    DamoTaskStartup(&led_task);

    DamoTaskInit(&uart_task, "uart", UartTask, DM_NULL,
                 uart_task_stack, 256, 3);    /* 优先级 3 */
    DamoTaskStartup(&uart_task);

    DamoTaskInit(&sensor_task, "sensor", SensorTask, DM_NULL,
                 sensor_task_stack, 128, 4);  /* 优先级 4 */
    DamoTaskStartup(&sensor_task);

    /* ---- 5. 创建定时器 (1s 周期) ---- */
    DamoTimerInit(&led_blink_timer, "blink", TimerHandler,
                  DM_NULL, 1000, DM_TIMER_PERIODIC);
    DamoTimerStart(&led_blink_timer);

    /* ---- 6. 启动调度器 (永不返回) ---- */
    dm_scheduler_start();

    /* 永远不会执行到这里 */
    while (1);
}
