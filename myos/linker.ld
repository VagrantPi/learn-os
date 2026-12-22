ENTRY(_start)                 /* 進入點符號 */

SECTIONS
{
        . = 0x80000;          /* 定位計數器:從 0x80000 開始排 */

        .text : {
                KEEP(*(.text.boot))   /* 開機碼放最前面,KEEP 防止被最佳化移除 */
                *(.text*)             /* 其餘所有程式碼 */
        }

        .rodata : { *(.rodata*) }     /* 唯讀資料:字串字面值等 */

        .data : { *(.data*) }         /* 有初值的全域變數 */

        /* .bss:未初始化全域變數。用符號標出頭尾,給 boot.S 清零用 */
        . = ALIGN(8);
        __bss_start = .;
        .bss : { *(.bss*) *(COMMON) }
        . = ALIGN(8);
        __bss_end = .;

        . = ALIGN(4096);
        __end = .;            /* 核心映像結束位址,之後記憶體配置器會用到 */
}
