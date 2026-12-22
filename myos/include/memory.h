#ifndef _MEMORY_H
#define _MEMORY_H
#include "types.h"

#define PAGE_SIZE 4096UL

extern char __end[];                 /* linker.ld 提供:核心結束位址 */
#define MEM_TOP  0x3B000000UL        /* 可用 RAM 上限(教學簡化值) */

void   mem_init(void);
void  *page_alloc(void);             /* 配置一個 4KB 頁,回傳實體位址 */
void   page_free(void *p);
void  *kmalloc(size_t size);
void   kfree(void *p);

#endif
