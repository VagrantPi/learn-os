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
        // ── 步驟 2:設定堆疊指標 ──
        // 堆疊往低位址成長,把 sp 設在 _start(0x80000)之下,
        // 這樣堆疊使用 0x80000 以下的空間,不會踩到程式碼。
        ldr     x0, =_start
        mov     sp, x0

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
