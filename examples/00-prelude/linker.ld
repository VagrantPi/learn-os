ENTRY(_start)
SECTIONS
{
        . = 0x80000;             /* kernel 載入位址 */
        .text : { KEEP(*(.text.boot)) *(.text*) }
        .rodata : { *(.rodata*) }
        .data : { *(.data*) }
        .bss  : { *(.bss*) }
}
