# DamoOS —— 超小嵌入式实时操作系统

[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Cortex--M%20%7C%20RISC--V-brightgreen.svg)]()

DamoOS 是一个专为**小容量、低性能单片机**设计的超小型 RTOS 内核。

**取 FreeRTOS 之极致紧凑，取 RT-Thread 之优雅链表，去两者之臃肿。**

---

## 为什么需要 DamoOS？

| 对比维度 | FreeRTOS V11 | RT-Thread Nano V4 | **DamoOS** |
|---------|-------------|-------------------|------------|
| 内核代码量 | ~5000+ 行 | ~3000+ 行 | **~3800 行** |
| TCB 大小 | ~80 字节 | ~200+ 字节 | **~80 字节** |
| 最小 ROM | ~4KB | ~5KB | **~2KB** |
| 最小 RAM | ~1KB | ~2KB | **~500B** |
| 对象命名 | 仅任务 | 全部对象 | **可裁剪** |
| 链表风格 | 嵌入式 ListItem | Linux container_of | **container_of** |
| Task Notification | ✅ | ❌ | ✅ |
| 优先级继承 | ✅ | ✅ | ✅ |
| 设备框架 | ❌ | ✅ | ❌ |
| SMP | ✅ | ✅ | ❌ |
| 代码可读性 | 中（宏太多） | 好 | **好** |

---

## 核心设计理念

> 一个能在 16KB Flash / 4KB RAM 单片机上跑起来的 RTOS，同时代码干净优雅。

- **从 FreeRTOS 取**：TCB 紧凑(sp 放第一位)、位图 O(1) 调度、Task Notification、heap_4 风格堆
- **从 RT-Thread 取**：`container_of` 双向链表、`list_for_each_entry` 遍历宏
- **去掉的臃肿**：对象继承体系、SMP、MPU、EventGroup、StreamBuffer、Co-Routine、device 框架

---

## 目录结构

```
damo_os/
├── inc/                 # 头文件
│   ├── dm_config.h      # 内核配置（唯一需要修改的文件）
│   ├── dm_kernel.h      # 总头文件
│   ├── dm_types.h       # 基础类型 & 编译器适配
│   ├── dm_list.h        # 双向链表（container_of 风格）
│   ├── dm_task.h        # 任务管理 API
│   ├── dm_sched.h       # 调度器 API
│   ├── dm_ipc.h         # IPC API
│   ├── dm_timer.h       # 定时器 API
│   ├── dm_heap.h        # 堆管理 API
│   └── dm_port.h        # 移植层接口
├── src/                 # 内核源码
│   ├── dm_task.c        # 任务管理
│   ├── dm_sched.c       # O(1) 位图调度器
│   ├── dm_ipc.c         # IPC 实现
│   ├── dm_timer.c       # 定时器实现
│   └── dm_heap.c        # 堆管理实现
├── port/                # 移植层
│   └── dm_port.c        # Cortex-M3/M4/M7 (GCC)
└── example/             # 示例
    └── example_main.c
```

---

## 快速开始

### 1. 配置内核

编辑 `dm_config.h`：

```c
#define DM_PRIORITY_MAX       32    // 最大优先级
#define DM_TICK_PER_SECOND    1000  // 系统 tick 频率
#define DM_USING_SEMAPHORE    1     // 使能信号量
#define DM_USING_MUTEX        1     // 使能互斥量（含优先级继承）
#define DM_USING_TASK_NOTIFY  1     // 使能任务通知
#define DM_USING_SOFT_TIMER   1     // 使能软件定时器
#define DM_USING_HEAP         1     // 使能动态堆
```

### 2. 写你的 main()

```c
#include "dm_kernel.h"

static dm_stack_t led_stack[128];
static dm_task_t   led_task;
static dm_sem_t    uart_sem;

void LedTask(void *param) {
    while (1) {
        DamoTaskDelayMs(500);
        GPIO_Toggle(LED_PIN);
    }
}

int main(void) {
    SystemClock_Config();     // 初始化时钟
    
    dm_init();                // 内核初始化
    
    DamoSemInit(&uart_sem, "uart", 1, 1, DM_IPC_FLAG_PRIO);
    
    DamoTaskInit(&led_task, "led", LedTask, NULL,
                 led_stack, 128, 5);
    DamoTaskStartup(&led_task);
    
    dm_scheduler_start();     // 启动调度器，永不返回
}
```

### 3. 编译

- **include path** 加入 `inc/`
- **源文件** 加入 `src/*.c` + `port/dm_port.c`
- 编译即可

**无需修改移植层**（如果你的 MCU 是 Cortex-M3/M4/M7）。

---

## API 速查

### 任务管理

| API | 说明 |
|-----|------|
| `DamoTaskInit(task, name, entry, param, stack, size, prio)` | 初始化任务（静态分配） |
| `DamoTaskStartup(task)` | 启动任务 |
| `DamoTaskDelay(ticks)` | 延时（tick 为单位） |
| `DamoTaskDelayMs(ms)` | 毫秒延时 |
| `DamoTaskSuspend(task)` | 挂起当前任务 |
| `DamoTaskResume(task)` | 恢复任务 |
| `DamoTaskYield()` | 主动让出 CPU |
| `DamoTaskPrioritySet(task, prio)` | 设置优先级 |
| `DamoTaskSelf()` | 获取当前任务句柄 |

### 信号量

| API | 说明 |
|-----|------|
| `DamoSemInit(sem, name, value, max, flag)` | 初始化信号量 |
| `DamoSemTake(sem, timeout)` | P 操作（获取） |
| `DamoSemGive(sem)` | V 操作（释放） |
| `DamoSemGiveFromISR(sem)` | ISR 中释放 |

### 互斥量（支持优先级继承 & 递归锁）

| API | 说明 |
|-----|------|
| `DamoMutexInit(mutex, name, flag)` | 初始化互斥量 |
| `DamoMutexTake(mutex, timeout)` | 获取锁 |
| `DamoMutexGive(mutex)` | 释放锁 |
| `DamoMutexGetOwner(mutex)` | 查询持有者 |

### 任务通知（零内存开销）

| API | 说明 |
|-----|------|
| `DamoTaskNotify(task, value, action)` | 发送通知 |
| `DamoTaskNotifyFromISR(task, value, action)` | ISR 中发送通知 |
| `DamoTaskNotifyWait(timeout, clear)` | 等待通知 |

### 定时器

| API | 说明 |
|-----|------|
| `DamoTimerInit(timer, name, cb, param, ticks, flag)` | 初始化定时器 |
| `DamoTimerStart(timer)` | 启动 |
| `DamoTimerStop(timer)` | 停止 |
| `DamoTimerReset(timer, ticks)` | 重置超时 |

### 堆管理

| API | 说明 |
|-----|------|
| `DamoMalloc(size)` | 分配内存 |
| `DamoFree(ptr)` | 释放内存 |
| `DamoRealloc(ptr, size)` | 重新分配 |
| `DamoHeapFreeSize()` | 获取空闲大小 |

### 内核

| API | 说明 |
|-----|------|
| `dm_init()` | 内核初始化 |
| `dm_scheduler_start()` | 启动调度器 |
| `DamoKernelTick()` | 获取系统 tick |

---

## 移植到其他架构

只需修改 `dm_port.c` 和 `dm_port.h`，实现以下函数：

| 函数 | 说明 |
|------|------|
| `dm_hw_stack_init()` | 伪造初始栈帧 |
| `dm_hw_interrupt_disable()` / `dm_hw_interrupt_enable()` | 开关中断 |
| `dm_hw_tick_init()` | 初始化 SysTick |
| `dm_hw_trigger_pendsv()` | 触发 PendSV |
| `dm_hw_start_first_task()` | 启动第一个任务 |
| `PendSV_Handler()` | 上下文切换（汇编） |
| `SVC_Handler()` | SVC 启动 |

默认支持：
- ✅ ARM Cortex-M3 / M4 / M7 (GCC)
- ✅ ARM Cortex-M0 / M0+（需将 CLZ 替换为 `__builtin_ctz`）
- 🔜 RISC-V (RV32I) 计划中

---

## 调度算法

- **O(1) 位图优先級调度**：32 位位图 + CLZ 硬件指令快速定位最高优先级
- **同优先级时间片轮转**：FIFO 链表，默认 10 tick 时间片
- **抢占/协作可选**：`DM_USING_PREEMPTION` 宏控制
- **PendSV 上下文切换**：ISR 退出后执行，保证实时性

---

## 内存占用（典型配置）

```
ROM 使用（-Os 优化）:
  内核核心     ~1.5KB
  + 信号量     ~0.3KB
  + 互斥量     ~0.5KB
  + 定时器     ~0.3KB
  + 堆管理     ~0.5KB
  ─────────────────
  合计         ~3KB

RAM 使用（5 任务 + 3 信号量 + 1 互斥量）:
  内核状态     ~200B
  + 5 个 TCB   ~400B
  + IPC 对象   ~100B
  ─────────────────
  合计（不含任务栈） ~700B
```

---

## License

MIT License. 随便用，随便改，保留版权声明即可。

---

## 参考 & 致谢

- [FreeRTOS](https://www.freertos.org/) —— TCB 紧凑设计、Task Notification、heap_4
- [RT-Thread](https://www.rt-thread.org/) —— container_of 链表范式、对象管理思想
- [Linux Kernel](https://www.kernel.org/) —— list.h 双向链表宏

---

## TODO（欢迎贡献）

- [ ] RISC-V (RV32I) 移植层
- [ ] ARM Cortex-M0/M0+ 移植层
- [ ] 消息队列
- [ ] 事件标志组
- [ ] CPU 使用率统计
- [x] ~~Task Notification~~ ✅
- [x] ~~优先级继承互斥量~~ ✅
