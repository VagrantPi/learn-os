#ifndef _MMIO_H
#define _MMIO_H
#include "types.h"

#define PBASE 0x3F000000UL          /* RPi3 / QEMU raspi3b 週邊基底 */

/* 對一個 MMIO 暫存器寫入 32-bit;volatile 確保編譯器不最佳化掉 */
static inline void mmio_write(uintptr_t reg, uint32_t val)
{
        *(volatile uint32_t *)reg = val;
}

/* 從一個 MMIO 暫存器讀 32-bit */
static inline uint32_t mmio_read(uintptr_t reg)
{
        return *(volatile uint32_t *)reg;
}
#endif
