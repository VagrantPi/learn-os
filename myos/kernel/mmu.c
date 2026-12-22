#include "types.h"
#include "memory.h"
#include "mmio.h"

/* 記憶體屬性:一般 RAM vs 裝置(不可快取、不可重排,給 MMIO) */
#define MAIR_DEVICE_nGnRnE 0x00
#define MAIR_NORMAL        0xFF
#define MAIR_VALUE ((MAIR_DEVICE_nGnRnE << 0) | (MAIR_NORMAL << 8))

/* 描述子(descriptor)旗標 */
#define PT_TABLE   0x3              /* L1/L2:指向下一層表 */
#define PT_BLOCK   0x1              /* L1:1GB 大塊;L2:2MB 大塊 */
#define PT_PAGE    0x3              /* L3:4KB 頁 */
#define PT_NORMAL  (1UL << 2)       /* AttrIndx=1 → MAIR 第 1 格 = normal */
#define PT_DEVICE  (0UL << 2)       /* AttrIndx=0 → MAIR 第 0 格 = device */
#define PT_AP_EL0  (1UL << 6)       /* AP[1]=1:EL0 也能存取 */
#define PT_AP_RO   (1UL << 7)       /* AP[2]=1:唯讀 */
#define PT_SH      (3UL << 8)       /* inner shareable */
#define PT_AF      (1UL << 10)      /* access flag,不設會 fault */
#define PT_PXN     (1UL << 53)      /* EL1 不可執行 */
#define PT_UXN     (1UL << 54)      /* EL0 不可執行 */

#define DEVICE_ATTR (PT_AF | PT_DEVICE | PT_PXN | PT_UXN)

/* T0SZ=25 → 虛擬位址 39 bits(512GB),查表從 L1 開始:L1 → L2 → L3 */
static uint64_t l1_table[512] __attribute__((aligned(4096)));
static uint64_t l2_table[512] __attribute__((aligned(4096)));  /* 0~1GB,每格 2MB */
static uint64_t l3_table[512] __attribute__((aligned(4096)));  /* 細切第一個 2MB,每格 4KB */

/* linker.ld 提供:使用者程式碼/資料的範圍 */
extern char __user_start[], __user_data_start[], __user_end[];

/* 第一個 2MB 裡(核心 + 使用者程式都在這)每一頁的權限 */
static uint64_t page_attr(uint64_t pa)
{
        uint64_t a = PT_PAGE | PT_AF | PT_SH | PT_NORMAL;

        if (pa >= (uint64_t)__user_start && pa < (uint64_t)__user_data_start)
                return a | PT_AP_EL0 | PT_AP_RO | PT_PXN;     /* 使用者程式碼:EL0 可執行、唯讀 */
        if (pa >= (uint64_t)__user_data_start && pa < (uint64_t)__user_end)
                return a | PT_AP_EL0 | PT_PXN | PT_UXN;       /* 使用者堆疊:EL0 可讀寫、不可執行 */
        return a | PT_UXN;                                    /* 其餘是核心的:EL0 碰不到 */
}

void mmu_init(void)
{
        /* L1[0] → L2(0~1GB);L1[1] = 1GB 裝置區塊(0x40000000:本地中斷控制器,計時器要用) */
        l1_table[0] = (uint64_t)l2_table | PT_TABLE;
        l1_table[1] = 0x40000000UL | PT_BLOCK | DEVICE_ATTR;

        /* L2[0] → L3(第一個 2MB 細切成 4KB 頁,才能分別設定核心頁與使用者頁) */
        l2_table[0] = (uint64_t)l3_table | PT_TABLE;
        for (int i = 0; i < 512; i++) {
                uint64_t pa = (uint64_t)i << 12;
                l3_table[i] = pa | page_attr(pa);
        }

        /* L2 其餘:2MB 大塊恆等映射;週邊區(>= PBASE)標成 device */
        for (int i = 1; i < 512; i++) {
                uint64_t pa = (uint64_t)i << 21;
                if (pa >= PBASE)
                        l2_table[i] = pa | PT_BLOCK | DEVICE_ATTR;
                else
                        l2_table[i] = pa | PT_BLOCK | PT_AF | PT_SH | PT_NORMAL | PT_UXN;
        }

        asm volatile("msr mair_el1, %0" :: "r"((uint64_t)MAIR_VALUE));

        uint64_t tcr = (25UL << 0)   /* T0SZ=25:39-bit VA,從 L1 開始查 */
                     | (3UL << 12)   /* SH0:inner shareable */
                     | (0UL << 14)   /* TG0:4KB granule */
                     | (1UL << 23);  /* EPD1:不用 TTBR1(高位址),關掉它的查表 */
        asm volatile("msr tcr_el1, %0" :: "r"(tcr));
        asm volatile("msr ttbr0_el1, %0" :: "r"((uint64_t)l1_table));

        asm volatile("dsb ish; tlbi vmalle1; dsb ish; isb");  /* 清掉舊的 TLB */
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        sctlr |= 1;                  /* M bit:啟用 MMU */
        asm volatile("msr sctlr_el1, %0; isb" :: "r"(sctlr));
}
