#include "types.h"
#include "memory.h"
#include "mmio.h"

/* 放進 .user.* section 的東西,頁表會開放給 EL0(見 mmu.c 的 page_attr) */
#define __user_text   __attribute__((section(".user.text"), noinline))
#define __user_rodata __attribute__((section(".user.rodata")))

static const char msg[] __user_rodata = "hello from EL0 via syscall!\n";

/* 使用者程式一:只能透過 syscall 做事 */
static void __user_text user_hello(void)
{
        /* x8=1(write),x0=fd,x1=buf,x2=len,svc #0 */
        asm volatile(
                "mov x8, #1\n"
                "mov x0, #1\n"
                "mov x1, %0\n"
                "mov x2, %1\n"
                "svc #0\n"
                :: "r"(msg), "r"(sizeof(msg) - 1) : "x0", "x1", "x2", "x8", "memory");
        asm volatile("mov x8, #2; mov x0, #0; svc #0");  /* exit(0) */
}

/* 使用者程式二:不守規矩,想直接寫 UART → 應該被 MMU 擋下 */
static void __user_text user_bad(void)
{
        *(volatile uint32_t *)(PBASE + 0x201000) = 'X';
        asm volatile("mov x8, #2; mov x0, #1; svc #0");  /* 走不到這裡 */
}

/* 每個使用者程式一頁堆疊,同樣放在 EL0 可存取的區域 */
static char user_stack[2][PAGE_SIZE]
        __attribute__((section(".user.data"), aligned(16)));

/* 降到 EL0 執行 fn:設好回去的位址、EL0 堆疊、目標狀態,然後 eret */
static void enter_el0(void (*fn)(void), void *user_sp)
{
        asm volatile(
                "msr daifset, #2\n"       /* 設定 ELR/SPSR 期間不能被中斷打斷 */
                "msr elr_el1, %0\n"       /* eret 要跳的位址 */
                "msr sp_el0, %1\n"        /* EL0 的堆疊 */
                "msr spsr_el1, xzr\n"     /* SPSR=0:EL0t、DAIF 全開(EL0 照樣收得到計時器中斷) */
                "eret\n"
                :: "r"(fn), "r"(user_sp));
        __builtin_unreachable();
}

static void (*const user_progs[])(void) = { user_hello, user_bad };

/* 給 task_create 用:arg 是第幾個使用者程式 */
void start_user(void *arg)
{
        long i = (long)arg;
        enter_el0(user_progs[i], user_stack[i] + PAGE_SIZE);
}
