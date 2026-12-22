#ifndef _VFS_H
#define _VFS_H
#include "types.h"

struct file;
/* 對映 Linux 的 struct file_operations */
struct file_ops {
        int  (*read)(struct file *f, void *buf, size_t len);
        int  (*write)(struct file *f, const void *buf, size_t len);
        void (*close)(struct file *f);
};
struct file {
        struct file_ops *ops;
        uint64_t pos;
        void *priv;
};

struct file *vfs_open(const char *path);
int  vfs_read(struct file *f, void *buf, size_t len);
void vfs_close(struct file *f);
#endif
