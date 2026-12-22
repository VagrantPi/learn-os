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

        /* 模組 7:使用者程式獨立成頁對齊的一區,頁表只開放這一區給 EL0 */
        . = ALIGN(4096);
        __user_start = .;
        .user.text : { *(.user.text*) *(.user.rodata*) }   /* EL0 可執行、唯讀 */
        . = ALIGN(4096);
        __user_data_start = .;
        .user.data : { *(.user.data*) }                     /* EL0 可讀寫(使用者堆疊) */
        . = ALIGN(4096);
        __user_end = .;

        /* .bss:未初始化全域變數。用符號標出頭尾,給 boot.S 清零用 */
        . = ALIGN(8);
        __bss_start = .;
        .bss : { *(.bss*) *(COMMON) }
        . = ALIGN(8);
        __bss_end = .;

        /* 模組 8:嵌進核心的 FAT 映像(ramdisk)。放在使用者區之後,才不會把使用者區推出第一個 2MB */
        . = ALIGN(4096);
        .ramdisk : { *(.ramdisk) }

        . = ALIGN(4096);
        __end = .;            /* 核心映像結束位址,之後記憶體配置器會用到 */
}
