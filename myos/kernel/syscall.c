#include "types.h"
#include "kprintf.h"
#include "char_device.h"
#include "task.h"
#include "vfs.h"

/* 系統呼叫表:對映 Linux 的 sys_call_table */
typedef long (*syscall_fn)(long, long, long);

static long sys_write(long fd, long buf, long len)
{
        (void)fd;
        /* 教學簡化:直接相信使用者給的指標。真正的 OS 要先檢查 buf 是不是使用者自己的記憶體
         * (Linux 的 copy_from_user),否則使用者可以騙核心印出核心的秘密 */
        const char *s = (const char *)buf;
        for (long i = 0; i < len; i++)
                console->putc(console, s[i]);
        return len;
}

static long sys_exit(long code, long a1, long a2)
{
        (void)a1; (void)a2;
        kprintf("user exited with code %ld\n", code);
        task_exit();                 /* 不會返回:這個 task 結束,換別人跑 */
        return 0;
}

/* 模組 8:開檔、讀檔。fd 0~2 保留給標準輸入/輸出/錯誤,檔案從 3 開始 */
#define NR_FDS 8
static struct file *fd_table[NR_FDS];  /* 教學簡化:全系統共用一張表(Linux 是每個行程一張) */

static long sys_open(long path, long a1, long a2)
{
        (void)a1; (void)a2;
        struct file *f = vfs_open((const char *)path);
        if (!f)
                return -1;
        for (int fd = 3; fd < NR_FDS; fd++) {
                if (!fd_table[fd]) {
                        fd_table[fd] = f;
                        return fd;
                }
        }
        vfs_close(f);                  /* fd 用完了 */
        return -1;
}

static long sys_read(long fd, long buf, long len)
{
        if (fd < 3 || fd >= NR_FDS || !fd_table[fd])
                return -1;
        return vfs_read(fd_table[fd], (void *)buf, len);
}

#define NR_SYSCALLS 8
static syscall_fn syscall_table[NR_SYSCALLS] = {
        [1] = sys_write,
        [2] = sys_exit,
        [3] = sys_open,
        [4] = sys_read,
};

/* 由組語 el0_sync 呼叫:x0~x2 是參數,nr 是使用者放在 x8 的號碼 */
long do_syscall(long x0, long x1, long x2, long nr)
{
        if (nr <= 0 || nr >= NR_SYSCALLS || !syscall_table[nr]) {
                kprintf("bad syscall %ld\n", nr);
                return -1;
        }
        return syscall_table[nr](x0, x1, x2);
}

/* EL0 發生「不是 syscall」的同步例外(例如碰了沒權限的記憶體):殺掉這個 task,核心繼續跑 */
void el0_fault(uint64_t esr)
{
        uint64_t elr, far;
        asm volatile("mrs %0, elr_el1" : "=r"(elr));
        asm volatile("mrs %0, far_el1" : "=r"(far));
        kprintf("user fault: EC=0x%lx ELR=0x%lx FAR=0x%lx, killing task %d\n",
                esr >> 26, elr, far, current->pid);
        task_exit();
}
