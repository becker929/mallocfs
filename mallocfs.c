/*
 * mallocfs — "why write a file system, malloc exists"
 *
 * Every inode is a malloc'd struct. Every file is a realloc'd buffer.
 * Durability is provided by swap. fsync() is implemented as optimism.
 *
 *   build:  make
 *   test:   make test
 *   mount:  ./mallocfs -f /mnt/malloc
 *   umount: fusermount3 -u /mnt/malloc   (this is also `rm -rf`)
 */
#define FUSE_USE_VERSION 31
#include <fuse3/fuse.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct node {
    char *name;
    mode_t mode;
    char *data;                 /* the storage engine */
    size_t size;
    time_t mtime;
    struct node *parent, *child, *next; /* the B-tree (B stands for "basically a linked list") */
} node;

static node root = { .name = "", .mode = S_IFDIR | 0755 };

static node *lookup(const char *path) {
    node *n = &root;
    char *dup = strdup(path), *save, *tok;
    for (tok = strtok_r(dup, "/", &save); tok && n; tok = strtok_r(NULL, "/", &save)) {
        node *c = n->child;
        while (c && strcmp(c->name, tok)) c = c->next;
        n = c;
    }
    free(dup);
    return n;
}

static node *mknode(const char *path, mode_t mode) {
    char *dup = strdup(path), *slash = strrchr(dup, '/');
    *slash = 0;
    node *dir = lookup(*dup ? dup : "/"), *n = NULL;
    if (dir && S_ISDIR(dir->mode) && (n = calloc(1, sizeof *n))) {
        n->name = strdup(slash + 1);
        n->mode = mode;
        n->mtime = time(NULL);
        n->parent = dir;
        n->next = dir->child;   /* O(1) insert. suck it, ext4 */
        dir->child = n;
    }
    free(dup);
    return n;
}

static void unlink_node(node *n) {
    node **pp = &n->parent->child;
    while (*pp != n) pp = &(*pp)->next;
    *pp = n->next;
}

static int m_getattr(const char *path, struct stat *st, struct fuse_file_info *fi) {
    (void)fi;
    node *n = lookup(path);
    if (!n) return -ENOENT;
    memset(st, 0, sizeof *st);
    st->st_mode = n->mode;
    st->st_nlink = S_ISDIR(n->mode) ? 2 : 1;
    st->st_size = n->size;
    st->st_blocks = (n->size + 511) / 512;       /* so `du` tells the truth, unlike `df` */
    st->st_blksize = 4096;
    st->st_uid = getuid();
    st->st_gid = getgid();
    st->st_mtime = st->st_atime = st->st_ctime = n->mtime;
    return 0;
}

static int m_readdir(const char *path, void *buf, fuse_fill_dir_t fill, off_t off,
                     struct fuse_file_info *fi, enum fuse_readdir_flags fl) {
    (void)off; (void)fi; (void)fl;
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if (!S_ISDIR(n->mode)) return -ENOTDIR;
    fill(buf, ".", NULL, 0, 0);
    fill(buf, "..", NULL, 0, 0);
    for (node *c = n->child; c; c = c->next) fill(buf, c->name, NULL, 0, 0);
    return 0;
}

static int m_create(const char *path, mode_t mode, struct fuse_file_info *fi) {
    (void)fi;
    if (lookup(path)) return -EEXIST;
    return mknode(path, S_IFREG | (mode & 07777)) ? 0 : -ENOENT;
}

static int m_mkdir(const char *path, mode_t mode) {
    if (lookup(path)) return -EEXIST;
    return mknode(path, S_IFDIR | (mode & 07777)) ? 0 : -ENOENT;
}

static int m_truncate(const char *path, off_t len, struct fuse_file_info *fi) {
    (void)fi;
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if (S_ISDIR(n->mode)) return -EISDIR;
    char *p = realloc(n->data, len ? len : 1);   /* block allocator */
    if (!p) return -ENOSPC;                      /* "disk" full: download more RAM */
    if ((size_t)len > n->size) memset(p + n->size, 0, len - n->size);
    n->data = p;
    n->size = len;
    n->mtime = time(NULL);
    return 0;
}

static int m_read(const char *path, char *buf, size_t len, off_t off, struct fuse_file_info *fi) {
    (void)fi;
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if ((size_t)off >= n->size) return 0;
    if (off + len > n->size) len = n->size - off;
    memcpy(buf, n->data + off, len);             /* zero-copy (after this copy) */
    return len;
}

static int m_write(const char *path, const char *buf, size_t len, off_t off,
                   struct fuse_file_info *fi) {
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if (off + len > n->size) {
        int r = m_truncate(path, off + len, fi);
        if (r) return r;
    }
    memcpy(n->data + off, buf, len);
    n->mtime = time(NULL);
    return len;
}

static int m_unlink(const char *path) {
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if (S_ISDIR(n->mode)) return -EISDIR;
    unlink_node(n);
    free(n->data);                               /* TRIM support */
    free(n->name);
    free(n);
    return 0;
}

static int m_rmdir(const char *path) {
    node *n = lookup(path);
    if (!n) return -ENOENT;
    if (!S_ISDIR(n->mode)) return -ENOTDIR;
    if (n == &root) return -EBUSY;
    if (n->child) return -ENOTEMPTY;
    unlink_node(n);
    free(n->name);
    free(n);
    return 0;
}

static int m_rename(const char *from, const char *to, unsigned flags) {
    if (flags) return -EINVAL;
    node *n = lookup(from), *old = lookup(to);
    if (!n) return -ENOENT;
    if (old == n) return 0;
    if (old && (S_ISDIR(old->mode) ? m_rmdir(to) : m_unlink(to))) return -ENOTEMPTY;
    node *fresh = mknode(to, n->mode);
    if (!fresh) return -ENOENT;
    fresh->data = n->data;                       /* atomic rename: we moved a pointer */
    fresh->size = n->size;
    fresh->mtime = n->mtime;
    fresh->child = n->child;
    for (node *c = fresh->child; c; c = c->next) c->parent = fresh;
    unlink_node(n);
    free(n->name);
    free(n);
    return 0;
}

static int m_ok_path(const char *p, struct fuse_file_info *fi) { (void)p; (void)fi; return 0; }
static int m_chmod(const char *p, mode_t m, struct fuse_file_info *fi) {
    (void)fi; node *n = lookup(p); if (!n) return -ENOENT;
    n->mode = (n->mode & S_IFMT) | (m & 07777); return 0;
}
static int m_chown(const char *p, uid_t u, gid_t g, struct fuse_file_info *fi) {
    (void)p; (void)u; (void)g; (void)fi; return 0; /* ownership is a social construct */
}
static int m_utimens(const char *p, const struct timespec tv[2], struct fuse_file_info *fi) {
    (void)fi; node *n = lookup(p); if (!n) return -ENOENT;
    n->mtime = tv[1].tv_sec; return 0;
}
static int m_fsync(const char *p, int ds, struct fuse_file_info *fi) {
    (void)p; (void)ds; (void)fi;
    return 0; /* journaling: we believe in you */
}
static int m_statfs(const char *p, struct statvfs *sv) {
    (void)p;
    memset(sv, 0, sizeof *sv);
    sv->f_bsize = sv->f_frsize = 4096;
    sv->f_blocks = sv->f_bfree = sv->f_bavail = (fsblkcnt_t)1 << 50; /* 2^62 bytes = 4 EiB. trust me */
    sv->f_namemax = 255;
    return 0;
}

static const struct fuse_operations ops = {
    .getattr = m_getattr, .readdir = m_readdir, .create = m_create, .mkdir = m_mkdir,
    .open = m_ok_path, .read = m_read, .write = m_write, .truncate = m_truncate,
    .unlink = m_unlink, .rmdir = m_rmdir, .rename = m_rename, .chmod = m_chmod,
    .chown = m_chown, .utimens = m_utimens, .fsync = m_fsync, .statfs = m_statfs,
};

int main(int argc, char *argv[]) {
    /* -s: single-threaded. concurrency control is a skill issue we have opted out of */
    char *args[argc + 2];
    root.mtime = time(NULL);
    for (int i = 0; i < argc; i++) args[i] = argv[i];
    args[argc] = "-s";
    args[argc + 1] = NULL;
    return fuse_main(argc + 1, args, &ops, NULL);
}
