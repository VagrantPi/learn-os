.section ".text.boot"        // 放到最前面(由 linker.ld 保證)
.global _start
_start:
        // 只讓主核心(core 0)繼續,其餘核心停住
        mrs     x0, mpidr_el1
        and     x0, x0, #3
        cbnz    x0, halt         // core id != 0 → 去 halt
        // 設定堆疊指標到 0x80000(程式碼載入點以下往低位址長)
        ldr     x1, =_start
        mov     sp, x1
        bl      kmain            // 跳進 C
halt:
        wfe                      // 等事件(等於低功耗停住)
        b       halt
