/* void cpu_switch_to(struct task *prev, struct task *next)
 *   x0 = prev, x1 = next
 *   context 在 task 結構最前面,偏移量與 struct cpu_context 一致 */
.global cpu_switch_to
cpu_switch_to:
        mov     x10, #0              // context 從 offset 0 開始
        add     x8, x0, x10          // x8 = &prev->context
        mov     x9, sp
        // 存 prev 的 callee-saved
        stp     x19, x20, [x8], #16
        stp     x21, x22, [x8], #16
        stp     x23, x24, [x8], #16
        stp     x25, x26, [x8], #16
        stp     x27, x28, [x8], #16
        stp     x29, x9,  [x8], #16  // fp, sp
        str     x30,      [x8]       // pc = 返回位址(lr)
        // 載 next 的 callee-saved
        add     x8, x1, x10          // x8 = &next->context
        ldp     x19, x20, [x8], #16
        ldp     x21, x22, [x8], #16
        ldp     x23, x24, [x8], #16
        ldp     x25, x26, [x8], #16
        ldp     x27, x28, [x8], #16
        ldp     x29, x9,  [x8], #16
        ldr     x30,      [x8]
        mov     sp, x9
        ret                          // 跳到 next 的 pc(x30)

/* 新 task 第一次被切入時,pc 指到這裡。
 * task_create 事先把要跑的函式放 x19、參數放 x20。 */
.global ret_from_fork
ret_from_fork:
        msr     daifclr, #2          // 新 task 是在「中斷關著」時被切進來的,第一次開跑要打開 IRQ
        mov     x0, x20              // arg
        blr     x19                  // 呼叫 task 函式
        bl      task_exit            // 函式返回 → 結束這個 task
