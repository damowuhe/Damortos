/**
 * @file    dm_kernel.h
 * @brief   DamoOS 内核总头文件 (包含所有子模块)
 * @author  Damo
 *
 * 使用方法:
 *   #include "dm_kernel.h"
 *
 * 文件结构:
 *   dm_config.h  - 内核配置 (用户修改)
 *   dm_types.h   - 基础类型定义
 *   dm_list.h    - 双向链表
 *   dm_port.h    - 移植层接口
 *   dm_task.h    - 任务管理 API
 *   dm_sched.h   - 调度器 API
 *   dm_ipc.h     - IPC API (信号量/互斥量/任务通知)
 *   dm_timer.h   - 定时器 API
 *   dm_heap.h    - 堆管理 API
 */

#ifndef __DM_KERNEL_H__
#define __DM_KERNEL_H__

#include "dm_config.h"
#include "dm_types.h"
#include "dm_list.h"
#include "dm_port.h"
#include "dm_task.h"
#include "dm_sched.h"
#include "dm_ipc.h"
#include "dm_timer.h"
#include "dm_heap.h"

#endif /* __DM_KERNEL_H__ */
