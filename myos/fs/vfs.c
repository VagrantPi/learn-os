#include "vfs.h"
#include "fat32.h"
#include "memory.h"

/* FAT 版的 file_ops:priv 指向這個檔案在 FAT 上的位置 */
struct fat_file {
        uint32_t start, size;
};

static int fat_file_read(struct file *f, void *buf, size_t len)
{
        struct fat_file *ff = f->priv;
        int n = fat32_read(ff->start, ff->size, f->pos, buf, len);
        if (n > 0)
                f->pos += n;                   /* 讀完往後移,下次接著讀 */
        return n;
}

static void fat_file_close(struct file *f)
{
        kfree(f->priv);
        kfree(f);
}

static struct file_ops fat_file_ops = {
        .read  = fat_file_read,
        .write = NULL,                         /* 唯讀檔案系統 */
        .close = fat_file_close,
};

struct file *vfs_open(const char *path)
{
        uint32_t start, size;
        if (fat32_lookup(path, &start, &size) < 0)
                return NULL;

        struct file *f = kmalloc(sizeof(*f));
        struct fat_file *ff = kmalloc(sizeof(*ff));
        if (!f || !ff)
                return NULL;
        ff->start = start;
        ff->size  = size;
        f->ops  = &fat_file_ops;
        f->pos  = 0;
        f->priv = ff;
        return f;
}

int vfs_read(struct file *f, void *buf, size_t len)
{
        return f->ops->read ? f->ops->read(f, buf, len) : -1;
}

void vfs_close(struct file *f)
{
        if (f->ops->close)
                f->ops->close(f);
}
