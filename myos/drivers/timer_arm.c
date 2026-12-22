#include "types.h"
#include "mmio.h"
#include "irq.h"
#include "kprintf.h"
#include "task.h"

/* BCM local peripherals(per-core 中斷路由) */
#define LOCAL_BASE          0x40000000UL
#define CORE0_TIMER_IRQCNTL (LOCAL_BASE + 0x40)   /* 開啟哪個 timer 中斷路由到 core0 */
#define CORE0_IRQ_SOURCE    (LOCAL_BASE + 0x60)   /* 讀:core0 目前的中斷來源 */

#define TIMER_IRQ 3                                /* 我們給 CNTV 中斷一個邏輯編號(= 路由 bit 位置) */

static uint64_t interval;                          /* 每次中斷間隔(timer tick 數) */
static volatile uint64_t jiffies;                  /* 開機至今的 tick 計數 */

/* 讀寫 ARM generic timer 系統暫存器。
 * 用「虛擬計時器」CNTV(cntv_*)。
 * (實測 QEMU 11 raspi3b 的實體計時器 CNTP 不會觸發,CNTV 正常。) */
static inline uint64_t read_cntfrq(void) { uint64_t v; asm volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static inline void write_tval(uint64_t v) { asm volatile("msr cntv_tval_el0, %0" :: "r"(v)); }
static inline void enable_cnt(void)       { asm volatile("msr cntv_ctl_el0, %0" :: "r"(1UL)); }

static void timer_isr(unsigned int irq, void *data)
{
        (void)irq; (void)data;
        jiffies++;
        write_tval(interval);              /* 重新裝載,下一次中斷 */
        if (jiffies % 100 == 0)            /* 每 100 tick 印一次,避免洗版 */
                kprintf("tick! jiffies=%lu\n", jiffies);
        timer_tick();                      /* 模組 5:時間片用完就搶佔 */
}

/* 中斷控制器介面實作(這裡很精簡:enable 就是打開路由) */
static void bcm_enable(unsigned int irq)  { (void)irq; mmio_write(CORE0_TIMER_IRQCNTL, 1 << 3); } /* bit3 = nCNTVIRQ */
static void bcm_disable(unsigned int irq) { (void)irq; mmio_write(CORE0_TIMER_IRQCNTL, 0); }
static void bcm_ack(unsigned int irq)     { (void)irq; /* generic timer 靠重載 tval 清除 */ }
static struct irq_chip bcm_chip = { bcm_enable, bcm_disable, bcm_ack };

/* 給 irq_handler 查「現在是哪個 IRQ」 */
unsigned int bcm_pending_irq(void)
{
        uint32_t src = mmio_read(CORE0_IRQ_SOURCE);
        if (src & (1 << 3))                /* bit3 = CNTV(virtual timer) */
                return TIMER_IRQ;
        return 0xFFFFFFFF;
}

void timer_init(unsigned int hz)
{
        irq_init(&bcm_chip);
        uint64_t freq = read_cntfrq();     /* timer 頻率(Hz) */
        interval = freq / hz;              /* 想要每秒 hz 次中斷 */
        kprintf("timer: cntfrq=%lu, interval=%lu (%u Hz)\n", freq, interval, hz);
        request_irq(TIMER_IRQ, timer_isr, NULL);
        write_tval(interval);
        enable_cnt();
}

uint64_t timer_jiffies(void) { return jiffies; }
