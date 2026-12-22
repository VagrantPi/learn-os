#include "types.h"          /* NULL 定義在這(freestanding 沒有 <stddef.h> 的習慣用法) */
#include "char_device.h"

struct char_device *console = NULL;

void console_set(struct char_device *dev)
{
        console = dev;
}
