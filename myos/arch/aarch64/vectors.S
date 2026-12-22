/* 保存 x0~x30 + ELR_EL1 + SPSR_EL1 + SP_EL0 到堆疊(往下開 272 bytes,保持 16-byte 對齊)。
 * ELR/SPSR 一定要存:模組 5 會在中斷裡切換 task,別的 task 的中斷會覆蓋掉這兩個暫存器,
 * 被搶佔的 task 回來時若直接 eret,會跳到「別人」的 PC。 */
.macro kernel_entry
        sub     sp, sp, #272
        stp     x0,  x1,  [sp, #16 * 0]
        stp     x2,  x3,  [sp, #16 * 1]
        stp     x4,  x5,  [sp, #16 * 2]
        stp     x6,  x7,  [sp, #16 * 3]
        stp     x8,  x9,  [sp, #16 * 4]
        stp     x10, x11, [sp, #16 * 5]
        stp     x12, x13, [sp, #16 * 6]
        stp     x14, x15, [sp, #16 * 7]
        stp     x16, x17, [sp, #16 * 8]
        stp     x18, x19, [sp, #16 * 9]
        stp     x20, x21, [sp, #16 * 10]
        stp     x22, x23, [sp, #16 * 11]
        stp     x24, x25, [sp, #16 * 12]
        stp     x26, x27, [sp, #16 * 13]
        stp     x28, x29, [sp, #16 * 14]
        mrs     x21, elr_el1            /* 被打斷的指令位址 */
        mrs     x22, spsr_el1           /* 被打斷時的處理器狀態(含 DAIF) */
        mrs     x23, sp_el0             /* 模組 7:使用者程式的堆疊(別的使用者 task 會改掉它) */
        stp     x30, x21, [sp, #16 * 15]
        stp     x22, x23, [sp, #16 * 16]
.endm

.macro kernel_exit
        ldp     x22, x23, [sp, #16 * 16]
        ldp     x30, x21, [sp, #16 * 15]
        msr     elr_el1, x21            /* 先還原 ELR/SPSR/SP_EL0(x21~x23 下面會再被正確還原) */
        msr     spsr_el1, x22
        msr     sp_el0, x23
        ldp     x0,  x1,  [sp, #16 * 0]
        ldp     x2,  x3,  [sp, #16 * 1]
        ldp     x4,  x5,  [sp, #16 * 2]
        ldp     x6,  x7,  [sp, #16 * 3]
        ldp     x8,  x9,  [sp, #16 * 4]
        ldp     x10, x11, [sp, #16 * 5]
        ldp     x12, x13, [sp, #16 * 6]
        ldp     x14, x15, [sp, #16 * 7]
        ldp     x16, x17, [sp, #16 * 8]
        ldp     x18, x19, [sp, #16 * 9]
        ldp     x20, x21, [sp, #16 * 10]
        ldp     x22, x23, [sp, #16 * 11]
        ldp     x24, x25, [sp, #16 * 12]
        ldp     x26, x27, [sp, #16 * 13]
        ldp     x28, x29, [sp, #16 * 14]
        add     sp, sp, #272
        eret                          /* 回到被中斷處 */
.endm

/* 每個向量入口必須 128-byte 對齊,用 .align 7 (2^7=128) */
.macro ventry label
        .align 7
        b       \label
.endm

.align 11                             /* 向量表基底要 2KB(2^11)對齊 */
.global vectors
vectors:
        /* Current EL, SP_EL0 */
        ventry  unhandled          /* Synchronous */
        ventry  unhandled          /* IRQ */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Current EL, SP_ELx  ← 核心執行中 */
        ventry  unhandled          /* Synchronous */
        ventry  el1_irq            /* ★ IRQ:計時器走這裡 */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Lower EL, AArch64  ← 使用者程式(模組 7 用) */
        ventry  el0_sync           /* Synchronous:syscall(模組 7 實作) */
        ventry  el0_irq            /* IRQ */
        ventry  unhandled          /* FIQ */
        ventry  unhandled          /* SError */
        /* Lower EL, AArch32(用不到) */
        ventry  unhandled
        ventry  unhandled
        ventry  unhandled
        ventry  unhandled

el1_irq:
        kernel_entry
        bl      irq_handler         /* 呼叫 C 的中斷處理 */
        kernel_exit

el0_irq:
        kernel_entry
        bl      irq_handler
        kernel_exit

/* 模組 7:使用者程式的同步例外。svc → 系統呼叫;其他(例如越權存取)→ 殺掉該 task */
el0_sync:
        kernel_entry
        mrs     x25, esr_el1          // 例外原因暫存器
        lsr     x24, x25, #26         // EC 欄位(bit 26-31)
        cmp     x24, #0x15            // 0x15 = SVC from AArch64
        b.ne    1f
        // 是 syscall:從 trap frame 取出使用者的 x0、x1、x2、x8
        ldp     x0, x1, [sp, #16 * 0] // x0、x1
        ldr     x2,     [sp, #16 * 1] // x2
        ldr     x3,     [sp, #16 * 4] // x8 = 系統呼叫號
        bl      do_syscall
        str     x0, [sp, #16 * 0]     // 回傳值寫回 trap frame 的 x0,eret 後使用者就拿到了
        kernel_exit
1:      mov     x0, x25               // 不是 syscall:把 ESR 交給 C 處理
        bl      el0_fault             // 不會返回
        kernel_exit

unhandled:
        kernel_entry
        bl      unhandled_exception   /* 印錯誤後停住 */
        kernel_exit
