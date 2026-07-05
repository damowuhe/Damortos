/**
 * @file    dm_list.h
 * @brief   DamoOS 双向循环链表 (Linux 内核 container_of 风格)
 * @author  Damo
 * @note    参考 RT-Thread rtservice.h 和 Linux kernel list.h
 */

#ifndef __DM_LIST_H__
#define __DM_LIST_H__

#include "dm_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * 链表数据结构
 *===========================================================================*/

/**
 * 双向链表节点
 * 嵌入到需要使用链表的结构体中
 */
typedef struct dm_list_node {
    struct dm_list_node *next;      /* 指向下一个节点 */
    struct dm_list_node *prev;      /* 指向上一个节点 */
} dm_list_t;

/*===========================================================================
 * 链表初始化
 *===========================================================================*/

/**
 * @brief 初始化链表头
 * @param list 要初始化的链表
 */
dm_inline void dm_list_init(dm_list_t *list)
{
    list->next = list;
    list->prev = list;
}

/**
 * @brief 静态初始化链表
 */
#define DM_LIST_INIT(list)  { &(list), &(list) }

/*===========================================================================
 * 链表插入操作
 *===========================================================================*/

/**
 * @brief 在指定节点后插入新节点
 * @param pos 位置节点
 * @param node 新节点
 */
dm_inline void dm_list_insert_after(dm_list_t *pos, dm_list_t *node)
{
    pos->next->prev = node;
    node->next = pos->next;
    pos->next = node;
    node->prev = pos;
}

/**
 * @brief 在指定节点前插入新节点
 * @param pos 位置节点
 * @param node 新节点
 */
dm_inline void dm_list_insert_before(dm_list_t *pos, dm_list_t *node)
{
    pos->prev->next = node;
    node->prev = pos->prev;
    pos->prev = node;
    node->next = pos;
}

/**
 * @brief 在链表尾部插入节点 (插入到头节点的前面)
 * @param head 链表头
 * @param node 新节点
 */
dm_inline void dm_list_insert_tail(dm_list_t *head, dm_list_t *node)
{
    dm_list_insert_before(head, node);
}

/*===========================================================================
 * 链表删除操作
 *===========================================================================*/

/**
 * @brief 从链表中移除节点
 * @param node 要移除的节点
 * @note  移除后节点变为自环, 可以安全地再次移除
 */
dm_inline void dm_list_remove(dm_list_t *node)
{
    node->next->prev = node->prev;
    node->prev->next = node->next;
    node->next = node;
    node->prev = node;
}

/*===========================================================================
 * 链表查询操作
 *===========================================================================*/

/**
 * @brief 判断链表是否为空
 * @param list 链表头
 * @return DM_TRUE=空, DM_FALSE=非空
 */
dm_inline dm_bool_t dm_list_is_empty(const dm_list_t *list)
{
    return (dm_bool_t)(list->next == list);
}

/**
 * @brief 获取链表长度
 * @param list 链表头
 * @return 节点数量
 */
dm_inline dm_uint32_t dm_list_length(const dm_list_t *list)
{
    dm_uint32_t len = 0;
    const dm_list_t *p = list;
    while (p->next != list) {
        p = p->next;
        len++;
    }
    return len;
}

/**
 * @brief 获取链表第一个节点
 * @param head 链表头
 * @return 第一个节点的指针, 如果为空返回 head 本身
 */
dm_inline dm_list_t *dm_list_first(const dm_list_t *head)
{
    return head->next;
}

/**
 * @brief 获取链表最后一个节点
 * @param head 链表头
 * @return 最后一个节点的指针, 如果为空返回 head 本身
 */
dm_inline dm_list_t *dm_list_last(const dm_list_t *head)
{
    return head->prev;
}

/*===========================================================================
 * 链表遍历宏
 *===========================================================================*/

/**
 * @brief 遍历链表
 * @param pos  当前节点指针 (dm_list_t*)
 * @param head 链表头指针
 */
#define dm_list_for_each(pos, head) \
    for (pos = (head)->next; pos != (head); pos = pos->next)

/**
 * @brief 安全遍历链表 (可删除当前节点)
 * @param pos  当前节点指针
 * @param n    临时存储的下一个节点指针
 * @param head 链表头指针
 */
#define dm_list_for_each_safe(pos, n, head) \
    for (pos = (head)->next, n = pos->next; pos != (head); pos = n, n = pos->next)

/**
 * @brief 遍历链表获取包含结构体
 * @param pos    包含结构体指针
 * @param head   链表头指针
 * @param member 链表节点在结构体中的成员名
 */
#define dm_list_for_each_entry(pos, head, member) \
    for (pos = dm_container_of((head)->next, typeof(*(pos)), member); \
         &(pos)->member != (head); \
         pos = dm_container_of((pos)->member.next, typeof(*(pos)), member))

/**
 * @brief 安全遍历链表获取包含结构体 (可删除)
 * @param pos    包含结构体指针
 * @param n      临时存储
 * @param head   链表头指针
 * @param member 链表节点在结构体中的成员名
 */
#define dm_list_for_each_entry_safe(pos, n, head, member) \
    for (pos = dm_container_of((head)->next, typeof(*(pos)), member), \
         n = dm_container_of((pos)->member.next, typeof(*(pos)), member); \
         &(pos)->member != (head); \
         pos = n, n = dm_container_of((n)->member.next, typeof(*(n)), member))

/**
 * @brief 获取链表中第一个元素的结构体指针
 * @param head   链表头
 * @param type   结构体类型
 * @param member 链表节点成员名
 */
#define dm_list_first_entry(head, type, member) \
    dm_container_of((head)->next, type, member)

#ifdef __cplusplus
}
#endif

#endif /* __DM_LIST_H__ */
