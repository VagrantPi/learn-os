#include "types.h"
#include "char_device.h"
#include "kprintf.h"
#include "memory.h"
#include "irq.h"
#include "task.h"
#include "block_device.h"
#include "fat32.h"
#include "vfs.h"

struct char_device *uart_pl011_init(void);
void timer_init(unsigned int hz);
void mmu_init(void);
void start_user(void *arg);          /* kernel/user.c:降到 EL0 跑第 arg 個使用者程式 */
struct block_device *ramdisk_init(void);

/* 用 VFS 讀出整個檔案並印出(核心這端的 cat) */
static void kcat(const char *path)
{
        char buf[128];
        int n, total = 0;
        struct file *f = vfs_open(path);
        if (!f) {
                kprintf("%s: not found\n", path);
                return;
        }
        while ((n = vfs_read(f, buf, sizeof(buf) - 1)) > 0) {   /* 每次讀一段,f->pos 自動往後 */
                buf[n] = '\0';
                kprintf("%s", buf);
                total += n;
        }
        vfs_close(f);
        kprintf("(%d bytes)\n", total);
}

void kmain(void)
{
        struct char_device *uart = uart_pl011_init();
        console_set(uart);
        mem_init();

        mmu_init();
        uint64_t sctlr;
        asm volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
        kprintf("mmu: enabled (SCTLR_EL1.M=%lu)\n", sctlr & 1);   /* 能印出來 = UART(device)映射正確 */

        if (fat32_mount(ramdisk_init()) < 0)
                kprintf("mount failed\n");
        kprintf("ls /:\n");
        fat32_list();
        kprintf("reading /hello.txt ...\n--- file content ---\n");
        kcat("/hello.txt");
        kprintf("--------------------\n");
        kcat("/numbers.txt");                 /* 1800 bytes:跨好幾個叢集,驗證沿 FAT 鏈結讀取 */

        sched_init();
        task_create(start_user, (void *)2);   /* user_cat:EL0 用 open/read/write 讀檔 */

        timer_init(100);                      /* tick 有在跑 = 0x40000000 本地中斷控制器映射正確 */
        local_irq_enable();
        while (1)
                asm volatile("wfi");
}
