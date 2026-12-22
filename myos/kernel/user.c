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

/* 模組 8:把 svc 包成函式(就像 libc 的 syscall()),always_inline 確保它直接展開在使用者程式裡 */
static inline __attribute__((always_inline))
long usys(long nr, long a0, long a1, long a2)
{
        register long x8 asm("x8") = nr;
        register long x0 asm("x0") = a0;
        register long x1 asm("x1") = a1;
        register long x2 asm("x2") = a2;
        asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
        return x0;                             /* 回傳值在 x0 */
}

static const char cat_path[] __user_rodata = "/hello.txt";
static const char cat_tag[]  __user_rodata = "user cat: ";
static char cat_buf[64] __attribute__((section(".user.data")));

/* 使用者程式三(模組 8):open → read → write,像一個迷你 cat */
static void __user_text user_cat(void)
{
        long fd = usys(3, (long)cat_path, 0, 0);          /* open */
        long n = usys(4, fd, (long)cat_buf, sizeof(cat_buf));  /* read */
        usys(1, 1, (long)cat_tag, sizeof(cat_tag) - 1);
        usys(1, 1, (long)cat_buf, n);                     /* write 到螢幕 */
        usys(2, 0, 0, 0);                                 /* exit(0) */
}

/* 每個使用者程式一頁堆疊,同樣放在 EL0 可存取的區域 */
static char user_stack[3][PAGE_SIZE]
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

static void (*const user_progs[])(void) = { user_hello, user_bad, user_cat };

/* 給 task_create 用:arg 是第幾個使用者程式 */
void start_user(void *arg)
{
        long i = (long)arg;
        enter_el0(user_progs[i], user_stack[i] + PAGE_SIZE);
}
