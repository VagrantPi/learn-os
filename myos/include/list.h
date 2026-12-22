#ifndef _LIST_H
#define _LIST_H
#include "types.h"

#define offsetof(type, member) ((size_t)&((type *)0)->member)
#define container_of(ptr, type, member) \
        ((type *)((char *)(ptr) - offsetof(type, member)))

struct list_head {
        struct list_head *next, *prev;
};

/* 初始化成「指向自己」的空環狀串列 */
static inline void list_init(struct list_head *h)
{
        h->next = h;
        h->prev = h;
}

/* 在 prev 與 next 之間插入 n */
static inline void __list_add(struct list_head *n,
                              struct list_head *prev,
                              struct list_head *next)
{
        next->prev = n;
        n->next = next;
        n->prev = prev;
        prev->next = n;
}

/* 加到串列頭 */
static inline void list_add(struct list_head *n, struct list_head *head)
{
        __list_add(n, head, head->next);
}

/* 加到串列尾 */
static inline void list_add_tail(struct list_head *n, struct list_head *head)
{
        __list_add(n, head->prev, head);
}

/* 把 n 從串列移除 */
static inline void list_del(struct list_head *n)
{
        n->prev->next = n->next;
        n->next->prev = n->prev;
        n->next = n->prev = NULL;
}

static inline int list_empty(const struct list_head *h)
{
        return h->next == h;
}

/* 走訪:pos 依序指向每個節點 */
#define list_for_each(pos, head) \
        for (pos = (head)->next; pos != (head); pos = pos->next)

/* 取出外層結構 */
#define list_entry(ptr, type, member) container_of(ptr, type, member)

#endif
