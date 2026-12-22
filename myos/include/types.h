#ifndef _TYPES_H
#define _TYPES_H
/* freestanding:沒有 <stdint.h>,自己定義固定寬度型別 */
typedef unsigned char       uint8_t;
typedef unsigned short      uint16_t;
typedef unsigned int        uint32_t;
typedef unsigned long       uint64_t;
typedef signed char         int8_t;
typedef short               int16_t;
typedef int                 int32_t;
typedef long                int64_t;     /* kprintf 的 %d/%ld 會用到有號型別 */
typedef unsigned long       size_t;
typedef unsigned long       uintptr_t;
#define NULL ((void *)0)
#endif
