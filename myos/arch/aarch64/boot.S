.section ".text.boot"          // 放進特殊段,linker.ld 會把它排在最前面(0x80000)
.global _start

_start:
        // ── 步驟 1:只留主核心(core 0),其餘 3 核停住 ──
        mrs     x0, mpidr_el1  // 讀「多處理器親和暫存器」,低位含核心編號
        and     x0, x0, #3     // 取最低 2 bit = core id (0~3)
        cbz     x0, core0      // core id == 0 → 跳去 core0 繼續
        // 其餘核心:進入低功耗等待迴圈,先不用它們(模組 10 才做 SMP)
hang:
        wfe                    // Wait For Event,省電地停住
        b       hang

core0:
        // ── 步驟 1.5:降到 EL1(模組 4 加入)──
        // QEMU raspi3b 從 EL3 開機,真機韌體則交給我們 EL2;核心要跑在 EL1。
        // 不管從哪一層進來,都先把 EL1 的環境設好,再用 eret「假裝從例外返回」降下去。
        mrs     x0, CurrentEL
        lsr     x0, x0, #2             // CurrentEL 的 bit[3:2] 才是 EL 編號
        cmp     x0, #1
        b.eq    el1_entry              // 已經在 EL1(少見),直接往下

        mov     x1, #(1 << 31)         // HCR_EL2.RW=1:EL1 用 AArch64
        msr     hcr_el2, x1
        mov     x1, #3                 // CNTHCTL_EL2:允許 EL1 存取實體計時器
        msr     cnthctl_el2, x1
        msr     cntvoff_el2, xzr       // 虛擬計時器偏移 = 0
        ldr     x1, =0x30d00800        // SCTLR_EL1:保留位設 1,MMU/快取先關
        msr     sctlr_el1, x1

        mov     x1, #0x3c5             // SPSR:目標 = EL1h(用 SP_EL1),DAIF 全遮罩
        adr     x2, el1_entry          // 返回位址 = 下面的 el1_entry
        cmp     x0, #3
        b.ne    from_el2
        ldr     x3, =0x431             // SCR_EL3:NS=1(非安全)、RW=1(下層 AArch64)、bit4/5 保留位
        msr     scr_el3, x3
        msr     spsr_el3, x1
        msr     elr_el3, x2
        eret                           // EL3 → EL1
from_el2:
        msr     spsr_el2, x1
        msr     elr_el2, x2
        eret                           // EL2 → EL1

el1_entry:
        // ── 步驟 2:設定堆疊指標 ──
        // 注意:每個 EL 有自己的 sp,所以一定要在「降到 EL1 之後」才設。
        // 堆疊往低位址成長,把 sp 設在 _start(0x80000)之下,
        // 這樣堆疊使用 0x80000 以下的空間,不會踩到程式碼。
        ldr     x0, =_start
        mov     sp, x0

        /* 註冊例外向量表基底 */
        ldr     x0, =vectors
        msr     vbar_el1, x0

        // ── 步驟 3:清零 .bss ──
        // 全域/靜態的未初始化變數都在 .bss,C 標準保證它們是 0,
        // 但沒人幫我們清,得自己來。__bss_start / __bss_end 由 linker.ld 提供。
        ldr     x0, =__bss_start
        ldr     x1, =__bss_end
1:      cmp     x0, x1
        b.ge    2f             // x0 >= x1 → 清完了
        str     xzr, [x0]      // 把 0(xzr 是永遠為 0 的暫存器)寫入 *x0
        add     x0, x0, #8     // 前進 8 bytes(一次清一個 64-bit)
        b       1b
2:
        // ── 步驟 4:跳進 C 世界 ──
        bl      kmain          // 呼叫 C 的 kmain()
        // kmain 理論上不會返回;萬一返回了,停住以免亂跑
        b       hang
