#ifndef _CHAR_DEVICE_H
#define _CHAR_DEVICE_H

/* 通用字元裝置介面。
 * 任何「一次吐/吞一個字元」的東西都能實作它:
 * UART、未來的 framebuffer console、除錯埠……
 * 對映 Linux 的 struct file_operations。 */
struct char_device {
        int (*putc)(struct char_device *dev, char c);
        int (*getc)(struct char_device *dev);   /* 回傳字元;無資料可阻塞 */
        void *priv;                              /* 各實作的私有資料 */
};

/* 系統目前的主控台(console)。kprintf 往這裡輸出。 */
extern struct char_device *console;

void console_set(struct char_device *dev);

#endif
