#include "memory.h"
#include "list.h"
#include "kprintf.h"

/* 每個空閒頁的開頭直接放一個 list_head(反正這頁沒被用) */
struct free_page { struct list_head list; };

static struct list_head free_pages;
static uint64_t total_pages, free_count;

void mem_init(void)
{
        list_init(&free_pages);

        /* 從核心結束處(對齊到頁)開始,到 MEM_TOP,逐頁加入空閒串列 */
        uintptr_t start = ((uintptr_t)__end + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
        for (uintptr_t p = start; p + PAGE_SIZE <= MEM_TOP; p += PAGE_SIZE) {
                struct free_page *fp = (struct free_page *)p;
                list_add(&fp->list, &free_pages);
                total_pages++;
        }
        free_count = total_pages;
        kprintf("mem: %lu pages free (%lu MB)\n",
                total_pages, (total_pages * PAGE_SIZE) >> 20);
}

/* 配置一頁:從空閒串列拿一個下來 */
void *page_alloc(void)
{
        if (list_empty(&free_pages))
                return NULL;                 /* 記憶體用光 */
        struct list_head *n = free_pages.next;
        list_del(n);
        free_count--;
        return (void *)n;                    /* 頁的起始位址 */
}

/* 釋放一頁:放回空閒串列 */
void page_free(void *p)
{
        struct free_page *fp = (struct free_page *)p;
        list_add(&fp->list, &free_pages);
        free_count++;
}

/* 模組 9:給 shell 的 meminfo 用 */
uint64_t page_free_count(void)
{
        return free_count;
}
