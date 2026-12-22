#include "memory.h"
#include "list.h"

/* 每塊記憶體前面藏一個標頭,記錄大小,kfree 才知道還多少。
 * aligned(16):標頭本身 24 bytes,若不補齊,回傳給使用者的位址
 * (頁起點 + 24)只有 8-byte 對齊。補成 32 bytes 才真的 16-byte 對齊。 */
struct block {
        size_t size;              /* 使用者可用區的大小 */
        struct list_head list;    /* 串在空閒串列上(僅空閒時有效) */
} __attribute__((aligned(16)));

static struct list_head free_blocks;
static int inited;

static void heap_init(void)
{
        list_init(&free_blocks);
        inited = 1;
}

/* 跟頁框配置器要一頁,切成一個大 block 放進空閒串列 */
static void heap_grow(void)
{
        void *page = page_alloc();
        if (!page)
                return;
        struct block *b = (struct block *)page;
        b->size = PAGE_SIZE - sizeof(struct block);
        list_add(&b->list, &free_blocks);
}

void *kmalloc(size_t size)
{
        if (!inited)
                heap_init();
        size = (size + 15) & ~15UL;          /* 16-byte 對齊 */

        /* first-fit:找第一個夠大的空閒 block */
        struct list_head *pos;
        list_for_each(pos, &free_blocks) {
                struct block *b = list_entry(pos, struct block, list);
                if (b->size >= size) {
                        list_del(&b->list);
                        /* 回傳標頭後面的可用區 */
                        return (void *)((char *)b + sizeof(struct block));
                }
        }
        /* 沒有夠大的 → 跟頁框要更多再試一次 */
        heap_grow();
        list_for_each(pos, &free_blocks) {
                struct block *b = list_entry(pos, struct block, list);
                if (b->size >= size) {
                        list_del(&b->list);
                        return (void *)((char *)b + sizeof(struct block));
                }
        }
        return NULL;
}

void kfree(void *p)
{
        if (!p)
                return;
        /* 從使用者指標回推標頭,放回空閒串列 */
        struct block *b = (struct block *)((char *)p - sizeof(struct block));
        list_add(&b->list, &free_blocks);
}
